"""Apply the same minimal timing correction to current and frozen reference.

The frozen original baseline is kept intact. The corrected reference contains
no optimized CPU/memory/renderer changes and is used for differential tests.
"""
import re,shutil
from pathlib import Path
ROOT=Path(__file__).resolve().parents[1]
def correct(path):
    text=path.read_text(encoding='utf8')
    marker='/* Bound idle execution with the common absolute-position clock. */'
    assert marker not in text
    position=text.index('/**\n * Internal function used to read bytes.')
    text=text[:position]+marker+'\n#include "event_gap.h"\n\n'+text[position:]
    start=text.index('\tcase 0x76: /* HALT */');end=text.index('\n\tcase 0x77:',start)
    dispatch='\t\tPGB_OP(76)\n' if 'PGB_OP(76)' in text[start:end] else ''
    text=text[:start]+'''\tcase 0x76: /* HALT */
'''+dispatch+'''\t{
#ifdef PEANUT_GB_BATCH_TIMING
        __gb_sync_timers(gb);
#endif
        gb->gb_halt=true;inst_cycles=4;
        break;
    }
'''+text[end:]
    needle='gb->hram_io[IO_STAT] = (gb->hram_io[IO_STAT] & ~STAT_MODE) | IO_STAT_MODE_OAM_SCAN;\n\t\t\t\tgb->counter.lcd_count = 0;'
    assert text.count(needle)==1
    text=text.replace(needle,needle.split('\n')[0]+'\n                /* Retain instruction overshoot into the next scanline. */')
    needle='gb->counter.lcd_off_count -= LCD_FRAME_CYCLES;'
    pos=text.index(needle);pos=text.index('\n\t\t\tcontinue;',pos)
    text=text[:pos]+text[pos:].replace('\n\t\t\tcontinue;','\n            goto pgb_halt_next;',1)
    needle='\t/* 9288S: yield a halted CPU at each frame, also when the LCD is off. */'
    assert text.count(needle)==1
    text=text.replace(needle,'''        pgb_halt_next:
        if(gb->gb_halt&&!gb->gb_frame&&!(gb->hram_io[IO_IF]&gb->hram_io[IO_IE]))
            inst_cycles=__gb_next_event(gb);
'''+needle)
    if '#ifdef PEANUT_GB_BATCH_TIMING\nstatic uint_fast32_t __gb_event_gap' in text:
        start=text.index('static uint_fast32_t __gb_event_gap',text.index(needle))
        end=text.index('static void __gb_sync_timers',start)
        text=text[:start]+'''static void __gb_update_deadline(struct gb_s *gb){gb->timer_next=__gb_next_event(gb);}
'''+text[end:]
    path.write_text(text,encoding='utf8')
def main():
    reference=ROOT/'build/fullspeed/reference-timing'
    assert not reference.exists()
    for directory in ['src','third_party/peanut_gb']:
        shutil.copytree(ROOT/'build/fullspeed/baseline'/directory,reference/directory)
    source=ROOT/'third_party/peanut_gb/peanut_gb.h';correct(source)
    target=reference/'third_party/peanut_gb/peanut_gb.h';correct(target)
    shutil.copyfile(ROOT/'third_party/peanut_gb/event_gap.h',target.parent/'event_gap.h')
    print('Corrected current core and independent baseline reference; original backup unchanged')
if __name__=='__main__':main()
