#if defined(GB_ENABLE_FINE_PACING) && defined(GB_UI_COOPERATIVE_YIELD) && defined(GB_UI_QUEUED_INPUT)
#define GB_FINE_GAME_CLOCK 1
#ifndef GB_PROFILE_FINE_CLOCK
#define GB_PROFILE_FINE_CLOCK 1
#endif
#endif
#if defined(GB_ENABLE_PACED_LOOKAHEAD) && defined(GB_FINE_GAME_CLOCK) && !defined(GB_ENABLE_PROFILE)
#define GB_PACED_LOOKAHEAD 1
#endif
#include "emulator.h"
#include "ui.h"
#include "keyboard.h"
#include "runtime.c"
#include "timing.h"
#define LCD_MODE (*(volatile uint8_t *)0x00380200u)
#define LCD_VRAM ((volatile uint8_t *)0x003c0000u)
#ifndef GB_UI_SLICE_STEPS
#define GB_UI_SLICE_STEPS 512
#endif
#ifndef GB_UI_PENDING_FRAMES
#define GB_UI_PENDING_FRAMES 2
#endif
#ifndef GB_UI_YIELD_INTERVAL
#define GB_UI_YIELD_INTERVAL 10
#endif
static T_GUI_HWND window;
static uint8_t saved_lcd_mode;
static int saved_instant_paint;
static uint32_t last_clock,phase,last_pump,last_yield;
#ifdef GB_FINE_GAME_CLOCK
static uint32_t last_game_clock;
static int fine_game_clock;
#endif
#ifdef GB_PACED_LOOKAHEAD
static unsigned frame_ahead,frame_paced_output;
#endif
#if defined(GB_IDLE_VIDEO_PRIME) && defined(GB_FINE_GAME_CLOCK)
static PackedIdleVideo idle_video;
static unsigned idle_video_frame=~0u;
#endif
#if defined(GB_UI_COOPERATIVE_YIELD) && defined(GB_UI_QUEUED_INPUT)
static uint32_t last_input_check;
#endif
static unsigned pending_frames;
static int clock_failed;
static uint32_t last_presented_frame;
static int touching,key_held,timer_active,picker_pending,picker_active;
static MenuAction snapshot_pending;
static int controls_valid;
static uint8_t shown_controls;
static int key_matrix_enabled;
static KeyMatrix key_matrix;
static uint32_t last_key_sample;

#ifdef GB_UI_BENCHMARK
#include "../tools/ui_benchmark.h"
#endif

static uint8_t read_key_matrix(void){
    const volatile uint8_t *k5=(const volatile uint8_t *)0x000402c1u;
    const volatile uint8_t *p0=(const volatile uint8_t *)0x000402d1u;
    return matrix_gamepad_mask((*k5&0x0fu)|(*p0&0x30u));
}

static void poll_key_matrix(uint32_t now,unsigned interval){
    if(!key_matrix_enabled||now-last_key_sample<interval)return;
    last_key_sample=now;
    physical_pressed=matrix_sample(&key_matrix,read_key_matrix());
}

static int firmware_keydown(uint8_t key){
    const volatile uint8_t *states=(const volatile uint8_t *)0x0226816cu;
    if(!key_matrix_enabled)return 0;
    /* The keyboard state returned by the firmware's IAL GetKeyboardState
     * uses indices 1–6 for the same inputs. Synthetic GUI events do not set it. */
    for(unsigned i=0;i<sizeof(matrix_buttons);i++)
        if(matrix_buttons[i]==key)return states[i+1]!=0;
    return 0;
}

static uint32_t app_tick(void){
    SYSTIME time;
#if defined(GB_ENABLE_PROFILE) && !defined(GB_HOST)
    if(profile_stage==0)return tpDL_GUITable->GetTickCount();
#endif
    /* GUI GetTickCount advances when its event flag is consumed. It loses
     * elapsed time during long computations. Native ROS time is 40 Hz on
     * this firmware; normalize to the 400-Hz units used by the pacer. */
    if(tpDL_ROS33Table->ros33_get_tim(&time)!=0){clock_failed=1;return last_clock;}
    return time.ltime*10u;
}

#ifdef GB_UI_BENCHMARK
static unsigned app_frames_due(uint32_t *game_phase,uint32_t now){
#ifdef GB_FINE_GAME_CLOCK
    if(fine_game_clock)return gb_fine_frames_due(game_phase,gb_phase_tick()-last_game_clock);
#endif
    return gb_frames_due(game_phase,now-last_clock);
}
#endif
static void present(void){
    uint8_t mode=LCD_MODE;
    int playing=ui_mode==UI_PLAY;
#ifdef GB_ENABLE_TWO_BIT_GAME
    uint8_t target_mode=playing?0x11u:0x12u;
#else
    const uint8_t target_mode=0x12u;
#endif
    uint8_t pressed=game_controls();
    int controls_dirty=!controls_valid||shown_controls!=pressed;
    int instant=tpDL_GUITable->CheckInstantPaint();
    int mode_changed=(mode&0x17u)!=target_mode;
    int force=paint_pending||mode_changed||!instant;
    int new_frame=rendered_frame_count!=last_presented_frame;
#ifdef GB_PACED_LOOKAHEAD
    /* Neutral-input frames can finish before their normal display slot.
     * A firmware repaint may need the latest complete picture immediately. */
    if(playing&&fine_game_clock&&new_frame&&
            (frame_active||frame_ahead||(frame_paced_output&&!pending_frames))){
#ifdef GB_UI_BENCHMARK
        if(force)gb_ui_benchmark_forced_presentation();
#endif
        if(!force)new_frame=0;
    }
#endif
    int copy_game=!playing||force||new_frame;
    int copy_controls=!playing||force||controls_dirty;
    PROFILE_START(present_start);
    if(!copy_game&&!copy_controls)return;
#ifdef GB_UI_BENCHMARK
    uint32_t present_started=gb_phase_tick();
#endif
    /* The native 2-bpp virtual screen overlaps the second half of our 4-bpp
     * LCD. Disable deferred native blits while presenting our own surface. */
    if(!instant)tpDL_GUITable->SetInstantPaint(TRUE);
    if(mode_changed)LCD_MODE=(uint8_t)((mode&~0x17u)|target_mode);
    if(ui_mode!=UI_PLAY){render_ui();controls_valid=0;}
#ifndef GB_NEUTRAL_CONTROLS_CACHE
    else if(controls_dirty){
        render_controls();shown_controls=pressed;
        controls_valid=1;
    }
#endif
    if(!playing){
        gb_copy_video_words((volatile gb_video_word_t *)LCD_VRAM,
                            (const gb_video_word_t *)frame,GB_VIDEO_FRAME_BYTES/4);
    }else{
        if(copy_game){
            volatile gb_video_word_t *lcd=(volatile gb_video_word_t *)LCD_VRAM;
            const gb_video_word_t *pixels=(const gb_video_word_t *)complete_frame;
#ifdef GB_DIRTY_LCD_ROWS
            /* A consecutive frame can reuse untouched LCD rows. A repaint
             * or a missed presentation must reconstruct the whole image. */
            if(!force&&rendered_frame_count-last_presented_frame==1){
                if(complete_pixels_dirty)gb_copy_game_rows(lcd,pixels,*completed_rows);
            }else
#endif
                gb_copy_video_words(lcd,pixels,GB_VIDEO_GAME_BYTES/4);
        }
        if(copy_controls){
#ifdef GB_ENABLE_TWO_BIT_GAME
#ifdef GB_NEUTRAL_CONTROLS_CACHE
            copy_game_controls(LCD_VRAM+GB_VIDEO_GAME_BYTES,shown_controls,pressed,force||!controls_valid);
            shown_controls=pressed;controls_valid=1;
#else
            copy_four_gray_controls(LCD_VRAM+GB_VIDEO_GAME_BYTES);
#endif
#else
            gb_copy_video_words((volatile gb_video_word_t *)(LCD_VRAM+GB_VIDEO_GAME_BYTES),
                                (const gb_video_word_t *)(frame+GB_VIDEO_GAME_UI_BYTES),
                                (GB_VIDEO_FRAME_BYTES-GB_VIDEO_GAME_UI_BYTES)/4);
#endif
        }
    }
    video_submit_count++;
    if(playing&&copy_game&&new_frame){game_present_count++;last_presented_frame=rendered_frame_count;}
    paint_pending=0;
#ifdef GB_UI_BENCHMARK
    uint32_t present_finished=gb_ui_benchmark_work(UI_BENCH_PRESENT,present_started);
#ifdef GB_BENCHMARK_FRAME_TIMES
    if(playing&&copy_game&&new_frame)gb_ui_benchmark_frame_presented(present_finished);
#else
    (void)present_finished;
#endif
#endif
    PROFILE_ADD(present_ticks,present_start);
}
static void resume_game(void){
    if(!loaded)return;ui_mode=UI_PLAY;notice=NULL;key_pressed=touch_pressed=physical_pressed=0;phase=0;
    last_clock=last_pump=last_yield=app_tick();pending_frames=0;paint_pending=1;
    last_key_sample=last_clock;
#ifdef GB_FINE_GAME_CLOCK
    if(fine_game_clock)last_key_sample=last_game_clock=gb_phase_tick();
#endif
    /* A key used to close the menu needs to be released before gameplay. */
    if(key_matrix_enabled)matrix_reset(&key_matrix,read_key_matrix());
#ifdef GB_PACED_LOOKAHEAD
    frame_ahead=fine_game_clock&&frame_active;
    frame_paced_output=0;
#endif
#if defined(GB_IDLE_VIDEO_PRIME) && defined(GB_FINE_GAME_CLOCK)
    idle_video=(PackedIdleVideo){0};idle_video_frame=~0u;
#endif
#if defined(GB_UI_COOPERATIVE_YIELD) && defined(GB_UI_QUEUED_INPUT)
    last_input_check=last_clock;
#endif
    last_presented_frame=rendered_frame_count;
#if defined(GB_ENABLE_PROFILE) && !defined(GB_HOST)
    profile_begin();
#endif
}

static void close_menu(void){
    if(loaded)resume_game();
    else{
        ui_mode=UI_HOME;
        notice=NULL;
        paint_pending=1;
    }
}

#if defined(GB_NATIVE_IDLE_DECODE) && defined(GB_FINE_GAME_CLOCK)
static void prime_idle_rom(void){
    if(!fine_game_clock)return;
    unsigned priming=gb9288_native_prime_available();
#ifdef GB_PACED_NATIVE_BLOCKS
    if(!priming&&!gb_deferred_count)return;
#else
    if(!priming)return;
#endif
    enum { SLICE_TICKS=12, GUARD_TICKS=32, SCAN_ADDRESSES=64 };
    uint32_t started=gb_phase_tick(),now=started;
    unsigned left=gb_fine_ticks_left(phase,started-last_game_clock);
    if(left<=GUARD_TICKS)return;
    unsigned budget=left-GUARD_TICKS,scanned=0;
    if(budget>SLICE_TICKS)budget=SLICE_TICKS;
#ifdef GB_PACED_NATIVE_BLOCKS
    if(gb_deferred_count){
        gb9288_build_idle_block();
        now=gb_phase_tick();
        if(!priming||now-started>=budget)return;
    }
#endif
    do{
        unsigned count=SCAN_ADDRESSES-scanned;
        if(count>16)count=16;
        scanned+=gb9288_native_prime(count);
        now=gb_phase_tick();
    }while(now-started<budget&&scanned<SCAN_ADDRESSES&&gb_native_prime_address<gb9288_native_prime_limit());
#ifdef GB_UI_BENCHMARK
    gb_ui_benchmark_prime(now-started,left);
#endif
}
#endif

#if defined(GB_IDLE_VIDEO_PRIME) && defined(GB_FINE_GAME_CLOCK)
static void prime_idle_video(void){
    if(!fine_game_clock)return;
    if(idle_video_frame==frame_count&&!idle_video.planes[0].remaining&&!idle_video.planes[1].remaining)return;

    enum { SLICE_TICKS=12, GUARD_TICKS=36, SCAN_ROWS=16 };
    uint32_t started=gb_phase_tick(),now=started;
    unsigned left=gb_fine_ticks_left(phase,started-last_game_clock);
    if(left<=GUARD_TICKS)return;
    if(idle_video_frame!=frame_count){
        idle_video_frame=frame_count;
        packed_idle_video_prepare(&idle_video,&gb);
        if(!idle_video.planes[0].remaining&&!idle_video.planes[1].remaining)return;
        now=gb_phase_tick();
    }
    unsigned budget=left-GUARD_TICKS,scanned=0;
#ifdef GB_UI_BENCHMARK
    unsigned prepared=0;
#endif
    if(budget>SLICE_TICKS)budget=SLICE_TICKS;
    while(now-started<budget&&scanned<SCAN_ROWS){
        unsigned result=packed_idle_video_row(&idle_video,&gb);
        if(result==PACKED_IDLE_DONE)break;
        scanned++;
#ifdef GB_UI_BENCHMARK
        prepared+=result==PACKED_IDLE_PREPARED;
#endif
        now=gb_phase_tick();
    }
#ifdef GB_UI_BENCHMARK
    gb_ui_benchmark_video_prime(now-started,left,scanned,prepared);
#endif
}
#endif

#ifdef GB_UI_COOPERATIVE_YIELD
static PRI gui_priority;

static void init_cooperative_yield(void){
    ID task_id;
    if((uintptr_t)tpDL_ROS33Table->ros33_chg_pri!=0x02093ac8u||
       (uintptr_t)tpDL_ROS33Table->ros33_rot_rdq!=0x02093b7au||
       tpDL_ROS33Table->ros33_get_tid(&task_id)!=0||task_id!=1)return;

    /* The 20060802 ROS keeps zero-based current/initial priorities at
     * these offsets. Change the current task only through its ROS API. */
    uintptr_t base=*(const volatile uint32_t *)0x022523f8u;
    uintptr_t task=*(const volatile uint32_t *)0x02319df8u;
    if(base<0x02000000u||base>=0x027ff000u||(base&3u)||task!=base+72)return;
    if(*(const volatile uint8_t *)(task+0x3c)==5&&
       *(const volatile uint8_t *)(task+0x3d)==5)gui_priority=6;
}

static int yield_ready_queue(void){
    if(!gui_priority)return 0;
    if(tpDL_ROS33Table->ros33_chg_pri(TSK_SELF,7)==0){
        ER rotated=tpDL_ROS33Table->ros33_rot_rdq(TPRI_RUN);
        ER restored=tpDL_ROS33Table->ros33_chg_pri(TSK_SELF,gui_priority);
        if(restored!=0){
            pause_game();
            notice="系统调度异常";
            gui_priority=0;
            return 1;
        }
        if(rotated==0)return 1;
    }
    gui_priority=0;
    return 0;
}

#ifdef GB_UI_QUEUED_INPUT
static int active_game_message_due(uint32_t now){
    if(now-last_input_check<10u)return 0;
    last_input_check=now;
    /* A pending FPT6 pen sample still goes through the firmware to retain
     * its coordinates, debouncing and touch-up events. The periodic pump
     * also delivers keyboard events that aren't visible in the GUI queue. */
    const volatile uint8_t *pen_irq=(const volatile uint8_t *)0x00040287u;
    return (*pen_irq&0x10u)||tpDL_GUITable->HavePendingMessage(window)||now-last_pump>=20u;
}
#endif
#endif

static void yield_to_system(void){
#ifdef GB_UI_BENCHMARK
    uint32_t started=gb_phase_tick();
#endif
    int rotated=0;
#ifdef GB_UI_COOPERATIVE_YIELD
    rotated=yield_ready_queue();
#endif
    if(!rotated)tpDL_ROS33Table->ros33_dly_tsk(1);
#ifdef GB_UI_BENCHMARK
    gb_ui_benchmark_wait(rotated?UI_BENCH_READY:UI_BENCH_SLEEP,started);
#endif
    last_yield=app_tick();
}

static int save_before_switch(void){
    if(!emulator_save()){notice=emu_error;paint_pending=1;return 0;}return 1;
}
/* Run the firmware modal loop outside our callback, after the opening input
 * has been released. The owner must not be WS_EX_TOPMOST: it would cover
 * the firmware-owned dialog. Native GUI drawing also requires its LCD mode. */
static void open_rom_picker(void){
    static char default_dir[]="A:\\";
    T_GUI_FileDlgInf dialog;const T_GUI_FileDlgFPath *head;
    char path[PATH_CAP];int result,length,selected=0;
    picker_pending=0;
    if(!save_before_switch())return;
    key_pressed=touch_pressed=0;touching=key_held=0;notice=NULL;
    memset(&dialog,0,sizeof(dialog));memset(path,0,sizeof(path));
    dialog.num=1;dialog.bOpenFileDlg=TRUE;dialog.attrib=0xff;
    dialog.defualtDir=default_dir;dialog.filter="*.gb|*.gbc||";
    picker_active=1;
    if(timer_active){tpDL_GUITable->KillTimer(window,1);timer_active=0;}
    /* Both LCD depths use the same memory. Hand over a white surface so the
     * native scanout cannot decode menu pixels in the new format. */
    if((LCD_MODE&0x07u)!=(saved_lcd_mode&0x07u)){
        volatile gb_video_word_t *pixels=(volatile gb_video_word_t *)LCD_VRAM;
        for(unsigned i=0;i<GB_VIDEO_FRAME_BYTES/sizeof(*pixels);i++)pixels[i]=~(gb_video_word_t)0;
    }
    LCD_MODE=saved_lcd_mode;
    tpDL_GUITable->SetInstantPaint(saved_instant_paint);
    tpDL_GUITable->ShowStatusBarAndDesktop(TRUE,FALSE);
    tpDL_GUITable->FileDlgInit();
    result=tpDL_GUITable->FileDialog(window,&dialog);
    tpDL_GUITable->ShowStatusBarAndDesktop(FALSE,FALSE);
    if(result==IDOK){
        head=tpDL_GUITable->FDlg_GetFPathHead();
        if(head){
            length=tpDL_GUITable->FDlg_GetPathNameLen(head);
            if(length>=0&&length<PATH_CAP-10&&
               tpDL_GUITable->FDlg_GetPathName(path,head)==0&&path[0])selected=1;
            else notice="ROM 路径过长";
            tpDL_GUITable->FDlg_MemFree((T_GUI_pFileDlgFPath)head);
        }
    }
    picker_active=0;key_pressed=touch_pressed=0;touching=key_held=0;
    tpDL_GUITable->SetActiveWindow(window);tpDL_GUITable->SetFocus(window);
    tpDL_GUITable->SetInstantPaint(TRUE);
    timer_active=tpDL_GUITable->SetTimer(window,1,1);
    if(!timer_active)quit_requested=1;
    phase=0;last_clock=app_tick();controls_valid=0;paint_pending=1;
    if(selected){
        if(emulator_open(path))resume_game();
        else{selection=0;notice=emu_error;}
    }
}
static void activate_selection(void){
    Menu menu=current_menu();
    MenuAction action=menu.items[selection].action;
    switch(action){
    case MENU_RESUME:close_menu();break;
    case MENU_PICK_ROM:picker_pending=1;break;
    case MENU_SAVE_SNAPSHOT:case MENU_LOAD_SNAPSHOT:snapshot_pending=action;break;
#ifdef GB_ENABLE_AUDIO
    case MENU_SOUND:notice=emulator_set_sound(!sound_enabled)?NULL:"声音开启失败";break;
#endif
    case MENU_HELP:ui_mode=UI_HELP;break;
    case MENU_EXIT:if(save_before_switch())quit_requested=1;break;
    }paint_pending=1;
}
static uint8_t map_key(unsigned k){
    switch(k){
    case SCANCODE_CURSORUP:case SCANCODE_CURSORBLOCKUP:return JOYPAD_UP;
    case SCANCODE_CURSORDOWN:case SCANCODE_CURSORBLOCKDOWN:return JOYPAD_DOWN;
    case SCANCODE_CURSORLEFT:case SCANCODE_CURSORBLOCKLEFT:return JOYPAD_LEFT;
    case SCANCODE_CURSORRIGHT:case SCANCODE_CURSORBLOCKRIGHT:return JOYPAD_RIGHT;
    case SCANCODE_ENTER:case SCANCODE_KEYPADENTER:case SCANCODE_Z:return JOYPAD_A;
    case SCANCODE_ESCAPE:case SCANCODE_X:return JOYPAD_B;
    case SCANCODE_SPACE:return JOYPAD_START;
    case SCANCODE_BACKSPACE:return JOYPAD_SELECT;
    default:return 0;
    }
}
static T_WORD window_proc(T_GUI_HWND w,T_WORD msg,T_GUI_WPARAM wp,T_GUI_LPARAM lp){
    uint8_t k;int x,y;
    if(msg==MSG_PAINT){T_GUI_HDC h=tpDL_GUITable->BeginPaint(w);tpDL_GUITable->EndPaint(w,h);paint_pending=1;return 0;}
    if(msg==MSG_ERASEBKGND||msg==MSG_TIMER)return 0;
#ifdef GB_UI_BENCHMARK
    if(msg==MSG_CLOSE){gb_ui_benchmark_fail(6);return 0;}
    if(msg==MSG_KEYDOWN||msg==MSG_KEYUP||msg==MSG_LBUTTONDOWN||msg==MSG_LBUTTONUP||msg==MSG_MOUSEMOVE)return 0;
#endif
    if(picker_active)return tpDL_GUITable->DefaultMainWinProc(w,msg,wp,lp);
    if(msg==MSG_KEYDOWN||msg==MSG_KEYUP){
        key_held=msg==MSG_KEYDOWN;k=map_key(wp);
        if(msg==MSG_KEYUP){key_pressed&=(uint8_t)~k;return 0;}
        if(ui_mode==UI_PLAY){
            if(wp==SCANCODE_TAB||wp==SCANCODE_F1)pause_game();
            else if(wp==SCANCODE_Z||wp==SCANCODE_X||!firmware_keydown(k))key_pressed|=k;
            return 0;
        }
        if(ui_mode==UI_HOME){
            if(k&JOYPAD_A)picker_pending=1;
            else if(wp==SCANCODE_TAB||wp==SCANCODE_F1)pause_game();
        }else if(ui_mode==UI_HELP){
            if(k&(JOYPAD_A|JOYPAD_B))ui_mode=UI_MENU;
        }else{
            Menu menu=current_menu();
            if(k&JOYPAD_UP)selection=(selection+menu.count-1)%menu.count;
            else if(k&JOYPAD_DOWN)selection=(selection+1)%menu.count;
            else if(k&JOYPAD_A)activate_selection();
            else if((k&JOYPAD_B)||wp==SCANCODE_TAB||wp==SCANCODE_F1)close_menu();
        }
        paint_pending=1;return 0;
    }
    if(msg==MSG_KILLFOCUS){key_pressed=touch_pressed=physical_pressed=0;touching=key_held=0;if(ui_mode==UI_PLAY)pause_game();return 0;}
    if(msg==MSG_LBUTTONDOWN||msg==MSG_LBUTTONUP||msg==MSG_MOUSEMOVE){
        x=(short)(lp&65535);y=(short)((unsigned)lp>>16);
        if(msg==MSG_LBUTTONUP){touch_pressed=0;touching=0;return 0;}
        if(msg==MSG_LBUTTONDOWN){
            touching=1;
            if(ui_mode==UI_HELP){ui_mode=UI_MENU;touching=0;paint_pending=1;return 0;}
            if(y>=146&&y<169&&x>=129){
                if(ui_mode==UI_MENU)close_menu();else pause_game();
                touching=0;return 0;
            }
            if(ui_mode==UI_HOME&&(unsigned)x<LCD_WIDTH&&(unsigned)y<LCD_HEIGHT){
                picker_pending=1;return 0;
            }
            if(ui_mode==UI_MENU&&x>=MENU_LEFT&&x<MENU_LEFT+MENU_WIDTH&&y>=MENU_TOP){
                Menu menu=current_menu();
                int row=(y-MENU_TOP)/MENU_ROW_HEIGHT;
                if(row<menu.count){selection=row;activate_selection();return 0;}
            }
        }
        if(ui_mode==UI_PLAY&&touching)touch_pressed=touch_key(x,y);return 0;
    }
    if(msg==MSG_CLOSE){pause_game();selection=current_menu().count-1;return 0;}
    return tpDL_GUITable->DefaultMainWinProc(w,msg,wp,lp);
}
T_WORD App_Main(void){
    T_GUI_MainWinCreate create;T_GUI_Msg msg;unsigned i,due;uint32_t now,delta;int result,want_message;
    if(!tpDL_GUITable||!tpDL_FSTable||!tpDL_ROS33Table)return -1;
    if(tpDL_GUITable->GetScrWidth()!=160||tpDL_GUITable->GetScrHeight()!=240)return -1;
#ifdef GB_UI_COOPERATIVE_YIELD
    init_cooperative_yield();
#endif
    saved_lcd_mode=LCD_MODE;saved_instant_paint=tpDL_GUITable->CheckInstantPaint();
    memset(&create,0,sizeof(create));
    create.dwStyle=WS_VISIBLE;create.dwExStyle=WS_EX_NONE;create.spCaption=(const T_BYTE *)"gameboy";
    create.MainWindowProc=window_proc;create.rx=160;create.by=240;create.iBkColor=15;
    window=tpDL_GUITable->CreateMainWindow(&create);if(!window||window==HWND_INVALID)return -1;
    tpDL_GUITable->ShowStatusBarAndDesktop(FALSE,FALSE);tpDL_GUITable->ShowWindow(window,SW_SHOWNORMAL);
    tpDL_GUITable->SetActiveWindow(window);tpDL_GUITable->SetFocus(window);tpDL_GUITable->EnableKeyBoard();
    /* The 20060802 keyboard driver scans these six active-low inputs.
     * Confirm the GUI and IAL signatures before using the board registers. */
    key_matrix_enabled=(uintptr_t)tpDL_GUITable->GetMessage==0x02037720u&&
        *(const volatile uint32_t *)0x02380094u==0x02007a4au;
    tpDL_GUITable->EnableStandBy(FALSE);timer_active=tpDL_GUITable->SetTimer(window,1,1);
    if(!timer_active)quit_requested=1;
#ifdef GB_FINE_GAME_CLOCK
    if(gui_priority){
        gb_phase_clock_init();
        fine_game_clock=gb_phase_clock_period==293;
    }
#endif
    ui_mode=UI_HOME;paint_pending=1;present();last_clock=last_pump=last_yield=app_tick();
#ifdef GB_NEUTRAL_CONTROLS_CACHE
    prepare_game_controls();
#endif
#ifdef GB_UI_BENCHMARK
    if(!quit_requested)gb_ui_benchmark_start();
#endif
#ifdef GB_PROFILE_ROM
    if(emulator_open(GB_PROFILE_ROM))resume_game();else notice=emu_error;
#endif
    while(!quit_requested){
        now=app_tick();
        /* The default pump checks physical input once per native tick,
         * including ticks when the software queue reports no messages. */
        want_message=ui_mode!=UI_PLAY||(!frame_active&&!pending_frames)||
                     now-last_pump>=10u;
#if defined(GB_UI_COOPERATIVE_YIELD) && defined(GB_UI_QUEUED_INPUT)
        if(gui_priority&&ui_mode==UI_PLAY){
            int idle=!frame_active&&!pending_frames&&now==last_clock;
#ifdef GB_FINE_GAME_CLOCK
            /* The next GB deadline can precede the next native GUI tick. */
            if(fine_game_clock)idle=0;
#endif
            want_message=idle||active_game_message_due(now);
        }
#endif
#if defined(GB_ENABLE_PROFILE) && !defined(GB_HOST)
        if(profile_stage==0)want_message=1;
#endif
        if(want_message){
            uint32_t wait_start=app_tick();
#ifdef GB_UI_BENCHMARK
            uint32_t game_phase=phase;
            int game_work_due=frame_active||pending_frames||app_frames_due(&game_phase,wait_start);
            uint32_t message_start=gb_phase_tick();
#endif
            if(tpDL_GUITable->GetMessage(&msg,window)<=0)break;
#ifdef GB_UI_BENCHMARK
            gb_ui_benchmark_message(message_start,game_work_due);
#endif
            tpDL_GUITable->TranslateMessage(&msg);tpDL_GUITable->DispatchMessage(&msg);
            last_pump=app_tick();
            if(last_pump-wait_start>=10u)last_yield=last_pump;
        }
        if(quit_requested)break;
        if(picker_pending&&!touching&&!key_held)open_rom_picker();
        if(snapshot_pending&&!touching&&!key_held){
            int restore=snapshot_pending==MENU_LOAD_SNAPSHOT;
            snapshot_pending=MENU_RESUME;
            if(!emulator_snapshot(restore))notice=emu_error;
            else if(restore)resume_game();
            else notice="快照已保存";
            paint_pending=1;
        }
        if(quit_requested)break;
        now=app_tick();delta=now-last_clock;last_clock=now;
        if(clock_failed){pause_game();notice="系统时钟读取失败";}
        if(ui_mode==UI_PLAY){
#ifdef GB_FINE_GAME_CLOCK
            if(fine_game_clock){
                uint32_t game_clock=gb_phase_tick();
                poll_key_matrix(game_clock,GB_FINE_CLOCK_HZ/200u);
                due=gb_fine_frames_due(&phase,game_clock-last_game_clock);
                last_game_clock=game_clock;
            }else
#endif
            {
                poll_key_matrix(now,10u);
                due=gb_frames_due(&phase,delta);
            }
#if defined(GB_ENABLE_PROFILE) && !defined(GB_HOST)
            if(profile_stage==0){
                while(due--){if(!emulator_frame(game_controls())){pause_game();notice=emu_error;break;}}
            }else
#endif
            {
                pending_frames+=due;
#ifdef GB_PACED_LOOKAHEAD
                if(due&&frame_ahead){frame_ahead=0;pending_frames--;}
#endif
#ifdef GB_UI_BENCHMARK
                if(due)gb_ui_benchmark_queued(due,pending_frames);
#endif
                if(pending_frames>GB_UI_PENDING_FRAMES)pending_frames=GB_UI_PENDING_FRAMES;
                int run_slice=frame_active||pending_frames;
                uint8_t keys=game_controls();
#ifdef GB_PACED_LOOKAHEAD
                if(fine_game_clock&&!frame_active){
                    /* The completed game buffer is also the single display
                     * slot. Drain it before starting another frame. */
                    if(paint_pending||rendered_frame_count!=last_presented_frame)present();
                    run_slice=rendered_frame_count==last_presented_frame&&
                        (pending_frames||(!frame_ahead&&!picker_pending));
#ifdef GB_UI_BENCHMARK
                    if(gb_ui_benchmark_limit_reached())run_slice=0;
#endif
                }
#endif
#ifdef GB_UI_BENCHMARK
                if(run_slice)keys=gb_ui_benchmark_keys();
#endif
#ifdef GB_PACED_LOOKAHEAD
                if(run_slice&&fine_game_clock&&!frame_active){
                    frame_paced_output=!keys;
                    if(!pending_frames){
                        run_slice=!keys;
                        frame_ahead=run_slice;
#ifdef GB_UI_BENCHMARK
                        if(frame_ahead)gb_ui_benchmark_started_ahead();
#endif
                    }
                }
#endif
                if(run_slice){
#ifdef GB_PACED_NATIVE_BLOCKS
                    if(!frame_active)gb_block_late_frame=pending_frames>1;
#endif
#ifdef GB_PACED_LOOKAHEAD
                    if(!frame_active&&!frame_ahead)pending_frames--;
#else
                    if(!frame_active)pending_frames--;
#endif
#ifdef GB_UI_BENCHMARK
                    uint32_t slice_started=gb_phase_tick();
#ifdef GB_BENCHMARK_FRAME_TIMES
                    if(!frame_active)gb_ui_benchmark_frame_started(slice_started);
#endif
#endif
                    result=emulator_slice(keys,GB_UI_SLICE_STEPS);
#ifdef GB_UI_BENCHMARK
                    uint32_t slice_finished=gb_ui_benchmark_work(UI_BENCH_CORE,slice_started);
#endif
                    if(result<0){pause_game();notice=emu_error;}
                    else if(result>0){
#ifdef GB_UI_BENCHMARK
                        gb_ui_benchmark_frame(slice_finished);
#endif
                        tpDL_GUITable->ResetAutoCloseTimer();
                        /* Let background tasks run when computation has kept
                         * GetMessage from sleeping. Avoid a second wait when
                         * the normal message pump already yielded. */
                        unsigned interval=40u;
#ifdef GB_UI_COOPERATIVE_YIELD
                        if(gui_priority)interval=GB_UI_YIELD_INTERVAL;
#endif
                        if(app_tick()-last_yield>=interval)yield_to_system();
                    }
                }
            }
#ifdef GB_UI_COOPERATIVE_YIELD
            if(gui_priority&&!quit_requested&&ui_mode==UI_PLAY&&
               (int32_t)(now-last_yield)>=GB_UI_YIELD_INTERVAL)yield_to_system();
#endif
#ifdef GB_ENABLE_AUDIO
            if(gb_audio&&ui_mode==UI_PLAY&&!gb_audio_service()){
                pause_game();
                (void)emulator_set_sound(0);
                notice="声音开启失败";
            }
#endif
            /* Only GUI messages, a completed render or a paint request can
             * change anything that needs to be submitted between slices. */
            if(want_message||paint_pending||rendered_frame_count!=last_presented_frame)present();
#ifdef GB_UI_BENCHMARK
            gb_ui_benchmark_progress();
#endif
#if defined(GB_FINE_GAME_CLOCK) && (defined(GB_NATIVE_IDLE_DECODE) || defined(GB_IDLE_VIDEO_PRIME))
            if(!quit_requested&&ui_mode==UI_PLAY&&!frame_active&&!pending_frames&&!picker_pending){
#ifdef GB_IDLE_VIDEO_PRIME
                prime_idle_video();
#endif
#ifdef GB_NATIVE_IDLE_DECODE
                prime_idle_rom();
#endif
            }
#endif
#if defined(GB_ENABLE_PROFILE) && !defined(GB_HOST)
            gb_profile.loops++;gb_profile.elapsed_ticks=profile_tick()-gb_profile.start_tick;
            if(profile_stage<2&&gb_profile.elapsed_ticks>=30u*40u){
                gb_profile.active=0;gb_profile.rendered=rendered_frame_count;
                gb_profile.presented=game_present_count;gb_profile.submits=video_submit_count;
                gb_profile_runs[profile_stage]=gb_profile;
                profile_stage++;
#ifdef GB_PROFILE_ROM
                if(profile_stage==1&&emulator_open(GB_PROFILE_ROM))resume_game();
                else pause_game();
#else
                pause_game();
#endif
            }
#endif
        }else if(paint_pending)present();
#ifdef GB_UI_BENCHMARK
        if(ui_mode!=UI_PLAY&&!quit_requested)gb_ui_benchmark_fail(6);
#endif
    }
    emulator_close();if(timer_active)tpDL_GUITable->KillTimer(window,1);
    for(i=0;i<sizeof(frame);i++)LCD_VRAM[i]=0;LCD_MODE=saved_lcd_mode;
    tpDL_GUITable->SetInstantPaint(saved_instant_paint);
    tpDL_GUITable->EnableStandBy(TRUE);tpDL_GUITable->DestroyMainWindow(window);
    tpDL_GUITable->ThrowAwayMessages(window);tpDL_GUITable->ShowStatusBarAndDesktop(TRUE,TRUE);
    tpDL_GUITable->MainWindowCleanup(window);
#ifdef GB_UI_BENCHMARK
    gb_ui_benchmark_finish();
#endif
    return 0;
}
