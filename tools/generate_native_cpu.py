"""Generate a C33 register-resident CPU fast path. No ROM input is used."""
import json,re
from pathlib import Path
from profile_opcode_sequences import LENGTHS,CONTROL
ROOT=Path(__file__).resolve().parents[1]

def binary_alu_flags(a, b):
    result=a+b
    add=(8 if (result&255)==0 else 0)|(2 if (a&15)+(b&15)>15 else 0)|(result>>8)
    sub=(128 if a==b else 0)|64|(32 if (a&15)<(b&15) else 0)|(16 if a<b else 0)
    return sub|add

def linear_pc(operand):
    return ['.if !GB_NATIVE_CURSOR_PC_ENABLED',f'add %r6, {operand}','.endif']

def block_template(opcode, body, cycles, byte_count, operand_words):
    """Keep the instruction effects and mark the fields relocated at runtime."""
    name=f'.Lblock_template_{opcode:03x}'
    selected=[]
    active=[True]
    for line in body:
        if line.startswith('.if '):
            if line in ('.if GB_NATIVE_ALU_TABLE_ENABLED','.if GB_NATIVE_WRAM_CALLS_ENABLED',
                        '.if GB_NATIVE_FAST_WRAM_STORE_ENABLED','.if GB_NATIVE_STACK_CACHE_ENABLED'):
                active.append(False if line=='.if GB_NATIVE_STACK_CACHE_ENABLED' else active[-1])
                continue
            if line=='.if GB_NATIVE_VRAM_ENABLED':
                # Video observers must use the actual instruction clock. A
                # block guard can leave RAM writes on the fast path and send
                # a video write back to its original opcode handler.
                active.append(False)
                continue
            assert line[4:] in {'!GB_NATIVE_CURSOR_PC_ENABLED','GB_NATIVE_SHORT_EXTENSIONS_ENABLED',
                               'GB_NATIVE_LCD_EVENT_BATCH_ENABLED','GB_NATIVE_TIMER_OVERFLOW_BATCH_ENABLED',
                               'GB_NATIVE_WRAM_STACK_ENABLED','GB_NATIVE_HRAM_STACK_ENABLED',
                               '!GB_NATIVE_FAST_WRAM_STORE_ENABLED','GB_NATIVE_FAST_WRAM_READ_ENABLED',
                               'GB_NATIVE_CART_RAM_ENABLED'}
            active.append(active[-1])
        elif line=='.else':
            active[-1]=active[-2] and not active[-1]
        elif line=='.endif':
            active.pop()
        elif active[-1]:
            selected.append(line)
    assert len(active)==1
    end=[f'add %r6, {byte_count}',f'add %r8, {byte_count*8}',f'ld.w %r11, {cycles}','jp .Lngb_finish']
    code=[name+':'];fixups=[]
    position=0
    while position<len(selected):
        line=selected[position]
        if selected[position:position+4]==end:
            position+=4
            if position<len(selected):
                code.append(f'jp {name}_end')
            continue
        if selected[position:position+2]==['ext 4','ld.w %r11, [%r8]']:
            assert operand_words in (2,3)
            fixup=f'{name}_fix_{len(fixups)}';fixups.append((fixup,0))
            code.extend([fixup+':']+['ext 0']*(operand_words-1)+['ld.w %r11, 0'])
            position+=2
            # Decoded 8-bit operands in a block are already zero-extended.
            if position<len(selected) and selected[position]=='ld.ub %r11, %r11' and byte_count==2 and operand_words==2:
                position+=1
            continue
        if line in ('jp .Lngb_exit','call .Lngb_vram_store'):
            fixup=f'{name}_fix_{len(fixups)}'
            is_call=line.startswith('call')
            fixups.append((fixup,0x80000000 if is_call else 0x40000000))
            code.extend([fixup+':']+(['ext 0','ext 0','call 0'] if is_call else ['ext 0','jp 0']))
        else:
            assert 'jp .Lngb_finish' not in line and 'call .L' not in line,(opcode,line)
            code.append(re.sub(r'\.Lngb_(\d+)',lambda m:f'{name}_{m[1]}',line))
        position+=1
    code.append(f'{name}_end:')
    # Use linked addresses here. This assembler cannot resolve an inline
    # symbol difference in data when a relaxable branch precedes the symbol.
    code.extend(['.balign 4',f'{name}_relocations:'])
    code.extend(f'.long {fixup}+{kind}' for fixup,kind in fixups)
    flags=(1 if any('%r14' in line for line in selected) else 0)|(2 if any(kind==0x40000000 for _,kind in fixups) else 0)
    if any(kind==0x80000000 for _,kind in fixups):flags|=4
    entry=[f'.long {name}, {name}_end, {name}_relocations',f'.byte {len(fixups)}, {cycles}, {flags}, {operand_words}']
    return code,entry

def main():
    out=[];handlers={};cycle_counts={};event_targets=[];post_entries={};terminal_entries={};serial=0
    repeat_min_steps=40
    post_memory_entries=set()
    def emit(text):
        for line in text.splitlines():
            match=re.fullmatch(r'(srl|sra|sll) (%r\d+), (\d+)',line)
            if match and int(match[3])>8:
                n=int(match[3])
                while n:out.append(f'{match[1]} {match[2]}, {min(n,8)}');n-=min(n,8)
            else:out.append(line)
    def label():
        nonlocal serial
        serial+=1;return f'.Lngb_{serial}'
    def constant(reg,value):
        if -32<=value<=31:emit(f'ld.w %r{reg}, {value}')
        else:
            if value>0x7ffff:emit(f'ext {value>>19}')
            emit(f'ext {(value>>6)&8191}\nld.w %r{reg}, {(value&63)-64 if value&32 else value&63}')
    def mask(reg,value):
        if value in (255,65535):emit(f'.if GB_NATIVE_SHORT_EXTENSIONS_ENABLED\nld.{"ub" if value==255 else "uh"} %r{reg}, %r{reg}\n.else')
        if value>31:emit(f'ext {value>>6}')
        emit(f'and %r{reg}, {(value&63)-64 if value&32 else value&63}')
        if value in (255,65535):emit('.endif')
    def arithmetic(name,reg,value):
        if value>63:emit(f'ext {value>>6}')
        emit(f'{name} %r{reg}, {value&63}')
    def compare_positive(reg,value):
        if value>31:emit(f'ext {value>>6}')
        emit(f'cmp %r{reg}, {(value&63)-64 if value&32 else value&63}')
    stack_symbols={
        'gb9288_native_alu_flags':(12,'GB_NATIVE_ALU_TABLE_ENABLED'),
        'pgb_inc_flags':(16,None),'pgb_dec_flags':(20,None),
        'gb_native_fixed_pages':(24,'GB_NATIVE_FIXED_DECODE_PAGES_ENABLED'),
        'gb_native_banked_pages':(28,'GB_NATIVE_PINNED_BANKS_ENABLED'),
        'gb_native_decoded_tags':(32,'GB_NATIVE_MAPPED_DECODE_ENABLED'),
    }
    def raw_address(reg,symbol):emit(f'ext {symbol}@h\next {symbol}@m\nld.w %r{reg}, {symbol}@l')
    def address(reg,symbol):
        if symbol in stack_symbols:
            emit(f'.if GB_NATIVE_STACK_CACHE_ENABLED\nld.w %r{reg}, [%sp+{stack_symbols[symbol][0]}]\n.else')
        raw_address(reg,symbol)
        if symbol in stack_symbols:emit('.endif')
    def fail_if(condition,target='.Lngb_exit'):
        ok=label();inverse={'eq':'ne','ne':'eq','ult':'uge','uge':'ult','ugt':'ule','ule':'ugt'}[condition]
        emit(f'jr{inverse} {ok}\njp {target}\n{ok}:')
    # Fixed state: R0=request, A=R1, BC/DE/HL/SP=R2..R5,
    # deadline=R7, decoded cursor=R8, remaining budget=R9, F=R10.
    # R6 holds PC at a bridge or branch target. Cursor mode keeps
    # (PC * 8 - R8) in R6 between these boundaries.
    # R14 holds the decoded-page end in the non-sentinel variant.
    # R15 is reserved by the firmware.
    def advance_pc(operand):emit('\n'.join(linear_pc(operand)))
    def pc_value(reg):
        emit('.if GB_NATIVE_CURSOR_PC_ENABLED')
        if reg==6:emit('add %r6, %r8')
        else:emit(f'ld.w %r{reg}, %r8\nadd %r{reg}, %r6')
        emit(f'srl %r{reg}, 3')
        if reg!=6:emit(f'.else\nld.w %r{reg}, %r6')
        emit('.endif')
    def cache_pc():
        emit('.if GB_NATIVE_CURSOR_PC_ENABLED\nsll %r6, 3\nsub %r6, %r8\n.endif')
    def store_return_address(length):
        # R12 is the proven writable guest stack. A fused CALL/RET moves
        # the cursor normally and leaves the return address in guest RAM.
        emit('.if GB_NATIVE_CURSOR_PC_ENABLED\nld.w %r11, %r8\nadd %r11, %r6\nsrl %r11, 3')
        emit(f'add %r11, {length}\n.else\nadd %r6, {length}\nld.w %r11, %r6\n.endif')
        emit('ld.b [%r12]+, %r11\nsrl %r11, 8\nld.b [%r12], %r11')
    def wram_base(reg):
        emit(f'.if GB_NATIVE_STACK_CACHE_ENABLED\nld.w %r{reg}, [%sp+4]\n.else')
        emit(f'.if GB_NATIVE_WRAM_CALLS_ENABLED\next 56\nld.w %r{reg}, [%r0]\n.else')
        emit(f'ext 4\nld.w %r{reg}, [%r0]\next 48\nld.w %r{reg}, [%r{reg}]\n.endif\n.endif')
    def hram_base(reg):
        emit(f'.if GB_NATIVE_STACK_CACHE_ENABLED\nld.w %r{reg}, [%sp+8]\n.else\next 20\nld.w %r{reg}, [%r0]\n.endif')

    def read_byte(target=11,prefer_wram=False):
        mapped=label();done=label();wram=label();load=label()
        if prefer_wram:
            emit('.if GB_NATIVE_FAST_WRAM_READ_ENABLED')
            emit('ld.w %r13, %r11')
            arithmetic('sub',13,0xc000);compare_positive(13,0x1fff)
            emit(f'jrule {wram}\n.endif')
        emit('ld.w %r12, %r11\nsrl %r12, 12\nsll %r12, 2')
        emit('.if GB_NATIVE_STACK_CACHE_ENABLED\nld.w %r13, [%sp+0]\n.else\next 4\nld.w %r13, [%r0]\n.endif')
        emit('add %r12, %r13\nld.w %r12, [%r12]\ncmp %r12, 0')
        emit(f'jrne {mapped}')
        constant(13,0xff00);emit('cmp %r11, %r13');fail_if('ult')
        constant(13,0xff04);emit('cmp %r11, %r13');fail_if('eq')
        emit('.if GB_NATIVE_TIMER_OVERFLOW_BATCH_ENABLED\nadd %r13, 1\ncmp %r11, %r13')
        fail_if('eq');emit('.endif')
        constant(13,0xff10);emit('cmp %r11, %r13')
        io_ok=label();emit(f'jrult {io_ok}')
        constant(13,0xff40);emit('cmp %r11, %r13');fail_if('ult');emit(io_ok+':')
        emit('.if GB_NATIVE_LCD_EVENT_BATCH_ENABLED')
        for addr in (0xff41,0xff44):
            constant(13,addr);emit('cmp %r11, %r13');fail_if('eq')
        emit('.endif')
        hram_base(12);mask(11,255)
        emit(f'jp {done}\n{mapped}:');mask(11,4095)
        emit(f'{done}:\nadd %r12, %r11')
        if prefer_wram:
            emit(f'.if GB_NATIVE_FAST_WRAM_READ_ENABLED\njp {load}\n{wram}:')
            wram_base(12)
            emit(f'add %r12, %r13\n{load}:\n.endif')
        emit(f'ld.ub %r{target}, [%r12]')
    def immediate(offset=1):
        emit('ext 4\nld.w %r11, [%r8]');mask(11,255)
    def immediate16():
        emit('ext 4\nld.w %r11, [%r8]')
    def get8(reg,target=11):
        if reg==7:
            if target!=1:emit(f'ld.w %r{target}, %r1')
        elif reg==6:emit('ld.w %r11, %r4');read_byte(target,prefer_wram=True)
        else:
            if reg%2==0:emit(f'ld.w %r{target}, %r{2+reg//2}\nsrl %r{target}, 8')
            else:
                emit(f'.if GB_NATIVE_SHORT_EXTENSIONS_ENABLED\nld.ub %r{target}, %r{2+reg//2}\n.else\nld.w %r{target}, %r{2+reg//2}')
                mask(target,255);emit('.endif')
    def put8(reg,source=11):
        if reg==7:
            if source!=1:emit(f'ld.w %r1, %r{source}')
        else:
            pair=2+reg//2
            if reg%2==0:
                if source!=11:emit(f'ld.w %r11, %r{source}')
                mask(pair,255);emit(f'sll %r11, 8\nor %r{pair}, %r11')
            else:mask(pair,0xff00);emit(f'or %r{pair}, %r{source}')
    def write_pointer(cart_done=None):
        # Resolve a side-effect-free RAM store. Accumulator stores also accept
        # a mapped save bank, where a changed byte must set the dirty flag.
        hram=label();done=label()
        wram_direct=label()
        emit('.if GB_NATIVE_FAST_WRAM_STORE_ENABLED')
        arithmetic('sub',11,0xc000);compare_positive(11,0x2fff)
        emit(f'jrule {wram_direct}')
        arithmetic('add',11,0xc000);emit('.endif')
        constant(12,0xc000);emit('cmp %r11, %r12')
        if cart_done:
            emit('.if GB_NATIVE_CART_RAM_ENABLED')
            wram=label();unchanged=label()
            emit(f'jruge {wram}')
            # The memory map has a whole 8-KiB writable SRAM bank only when
            # the mapper enables it. A changed byte marks the save dirty.
            constant(12,0xa000);emit('cmp %r11, %r12');fail_if('ult')
            emit('sub %r11, %r12\next 4\nld.w %r12, [%r0]\next 40\nld.w %r12, [%r12]\ncmp %r12, 0')
            fail_if('eq')
            emit(f'add %r12, %r11\nld.ub %r11, [%r12]\ncmp %r11, %r1\njreq {unchanged}\nld.b [%r12], %r1')
            address(12,'ram_dirty');emit(f'ld.w %r11, 1\nld.w [%r12], %r11\n{unchanged}:')
            emit(f'jp {cart_done}')
            emit(f'{wram}:\n.else')
        fail_if('ult')
        if cart_done:emit('.endif')
        emit('.if !GB_NATIVE_FAST_WRAM_STORE_ENABLED')
        constant(12,0xf000);emit(f'cmp %r11, %r12\njruge {hram}')
        emit('.if GB_NATIVE_WRAM_STACK_ENABLED');wram_base(12)
        mask(11,8191);emit('.else')
        emit('ld.w %r12, %r11\nsrl %r12, 12\nsll %r12, 2\next 4\nld.w %r13, [%r0]\nadd %r12, %r13\nld.w %r12, [%r12]')
        mask(11,4095);emit(f'.endif\nadd %r12, %r11\njp {done}\n{hram}:\n.endif')
        constant(12,0xff80);emit('cmp %r11, %r12');fail_if('ult')
        constant(12,0xffff);emit('cmp %r11, %r12');fail_if('uge')
        hram_base(12);mask(11,255);emit('add %r12, %r11')
        emit(f'.if GB_NATIVE_FAST_WRAM_STORE_ENABLED\njp {done}\n{wram_direct}:')
        wram_base(12);mask(11,8191);emit('add %r12, %r11\n.endif')
        emit(done+':')
    def store_a(cycles,byte_count=1,step_pair=4,delta=0):
        done=label()
        write_pointer(cart_done=done)
        emit(f'ld.b [%r12], %r1\n{done}:')
        if delta:
            emit(('add' if delta>0 else 'sub')+f' %r{step_pair}, 1');mask(step_pair,65535)
        finish(cycles,byte_count)
    def finish(cycles,bytes=1,branch=False):
        if bytes:
            if branch:emit(f'add %r6, {bytes}')
            else:advance_pc(bytes)
        if bytes and not branch:emit(f'add %r8, {bytes*8}')
        constant(11,cycles)
        emit('jp .Lngb_finish_branch' if branch or not bytes else 'jp .Lngb_finish')
    def register_only(op):
        if op<0x40:
            if op in (0,7,0x0f,0x17,0x1f,0x2f,0x37,0x3f):return True
            if (op&15) in (1,3,9,11):return True
            return (op&7) in (4,5,6) and op>>3!=6
        if op<0x80:return (op&7)!=6 and ((op>>3)&7)!=6
        if op<0xc0:return (op&7)!=6
        return op&7==6 or op in (0xe8,0xf8,0xf9)
    def begin(op,max_cycles):
        cycle_counts[op]=max_cycles
        handlers[op]=f'.Lngb_op_{op:02x}';emit(handlers[op]+':')
        # The ordinary native memory handlers exit before any operation
        # that needs to synchronize the clock or run a mapper callback.
        event_guard(max_cycles,handlers[op],post=True,memory=not register_only(op))
    def event_guard(cycles,target,post=False,enabled=None,memory=False):
        stub=f'.Lngb_event_stub_{len(event_targets)}';event_targets.append((stub,target,enabled))
        emit(f'cmp %r7, {cycles}');fail_if('ule',stub)
        if post:
            post_entries[target]=target+'_post'
            emit(post_entries[target]+':')
            if memory:post_memory_entries.add(target)
    def post_dispatch(target):
        entry=post_entries.get(target,target)
        if target in post_memory_entries:
            emit(f'.if GB_NATIVE_POST_MEMORY_EVENTS_ENABLED\n.long {entry}\n.else\n.long {target}\n.endif')
        else:emit('.long '+entry)
    def resume_after_budget():
        emit('.if GB_NATIVE_TIGHT_DISPATCH_ENABLED\njp .Lngb_after_budget\n.else\njp .Lngb_fetch\n.endif')
    def draw_barrier(fallback,preceding_cycles=0):
        ready=label()
        emit(f'.if GB_NATIVE_DEFERRED_DRAW_ENABLED\next 84\nld.w %r13, [%r0]\ncmp %r13, 0\njreq {ready}')
        if preceding_cycles:arithmetic('add',13,preceding_cycles)
        # A negative R7 also covers the one-instruction event sentinel.
        emit(f'cmp %r7, %r13\njrgt {ready}\njp {fallback}\n{ready}:\n.endif')
    def zero_flags(reg,target):
        emit(f'ld.w %r{target}, %r{reg}\nsub %r{target}, 1\nsrl %r{target}, 8');mask(target,128)
    def stack_offset_flags(result):
        # R11 contains the signed offset. The sum's carries into bits
        # 4 and 8 become the guest half-carry and carry flags.
        emit(f'xor %r11, %r5\nxor %r11, %r{result}')
        emit('ld.w %r10, %r11\nsll %r10, 1');mask(10,32)
        emit('srl %r11, 4');mask(11,16);emit('or %r10, %r11')
    def stack_pair(offset,fallback):
        # Adjacent bytes inside C000–DFFF share one linear WRAM mapping.
        # Other address ranges and the last byte keep the general access path.
        emit('ld.w %r11, %r5');arithmetic('sub',11,0xc000-offset)
        compare_positive(11,0x1ffe)
        emit(f'jrugt {fallback}');wram_base(12);emit('add %r12, %r11')
    def hram_stack_pair(offset,fallback):
        # FFFD is the last pair start that leaves IE untouched.
        emit('ld.w %r11, %r5');arithmetic('sub',11,0xff80-offset)
        compare_positive(11,0x7d);emit(f'jrugt {fallback}')
        emit('.if GB_NATIVE_STACK_CACHE_ENABLED\nld.w %r12, [%sp+36]\n.else')
        hram_base(12);arithmetic('add',12,128)
        emit('.endif\nadd %r12, %r11')
    def push_pointers():
        general=label();done=label();single=label()
        emit('.if GB_NATIVE_WRAM_STACK_ENABLED')
        stack_pair(-2,general)
        emit(f'ld.w %r14, %r12\nadd %r14, 1\njp {done}\n{general}:\n.endif')
        emit('.if GB_NATIVE_HRAM_STACK_ENABLED')
        hram_stack_pair(-2,single)
        emit(f'ld.w %r14, %r12\nadd %r14, 1\njp {done}\n{single}:\n.endif')
        emit('ld.w %r11, %r5\nsub %r11, 1');mask(11,65535);write_pointer();emit('ld.w %r14, %r12')
        emit('ld.w %r11, %r5\nsub %r11, 2');mask(11,65535);write_pointer()
        emit(f'.if GB_NATIVE_WRAM_STACK_ENABLED\n{done}:\n.endif')
    def pop_value():
        general=label();done=label();single=label()
        emit('.if GB_NATIVE_WRAM_STACK_ENABLED')
        stack_pair(0,general)
        emit(f'ld.ub %r14, [%r12]+\nld.ub %r11, [%r12]\njp {done}\n{general}:\n.endif')
        emit('.if GB_NATIVE_HRAM_STACK_ENABLED')
        hram_stack_pair(0,single)
        emit(f'ld.ub %r14, [%r12]+\nld.ub %r11, [%r12]\njp {done}\n{single}:\n.endif')
        emit('ld.w %r11, %r5');read_byte();emit('ld.w %r14, %r11\nld.w %r11, %r5\nadd %r11, 1');mask(11,65535);read_byte()
        emit(f'.if GB_NATIVE_WRAM_STACK_ENABLED\n{done}:\n.endif')
        emit('sll %r11, 8\nor %r11, %r14\nadd %r5, 2');mask(5,65535)
    def call_stack(offset,fallback):
        emit('ld.w %r11, %r5')
        arithmetic('sub',11,0xc000-offset)
        compare_positive(11,0x1ffe)
        emit(f'jrugt {fallback}');wram_base(12);emit('add %r12, %r11')
    def try_vram_store(pair,src,cycles,bytes=1,delta=0):
        ordinary=label();emit('.if GB_NATIVE_VRAM_ENABLED')
        emit(f'ld.w %r11, %r{pair}\nsrl %r11, 13\ncmp %r11, 4\njrne {ordinary}')
        get8(src);emit(f'ld.w %r12, %r11\nld.w %r11, %r{pair}\ncall .Lngb_vram_store\ncmp %r11, 0');fail_if('eq')
        if delta:emit(('add' if delta>0 else 'sub')+f' %r{pair}, 1');mask(pair,65535)
        finish(cycles,bytes);emit(ordinary+':\n.endif')
    def branch_if_guest(condition,target):
        # The extended AND copies a masked register and sets the C33 Z flag.
        # The guest flags in R10 remain intact for either outcome.
        flag=128 if condition in ('z','nz') else 16
        emit(f'ext {flag}\nand %r12, %r10\njr{"ne" if condition in ("z","c") else "eq"} {target}')
    def taken_condition(condition,cycles,bytes):
        if not condition:return
        taken=label();branch_if_guest(condition,taken)
        finish(cycles,bytes);emit(taken+':')
    def load_cpu():
        emit('ld.w %r14, [%r0]\next 1\nld.ub %r1, [%r14]\nld.ub %r10, [%r14]')
        for reg,offset in [(2,2),(3,4),(4,6),(5,8),(6,10)]:emit(f'ext {offset}\nld.uh %r{reg}, [%r14]')
    def save_cpu():
        emit('ld.w %r14, [%r0]\nld.b [%r14], %r10\next 1\nld.b [%r14], %r1')
        for reg,offset in [(2,2),(3,4),(4,6),(5,8),(6,10)]:emit(f'ext {offset}\nld.h [%r14], %r{reg}')
    emit('.text\n.balign 4\n.globl gb9288_native_execute\n.type gb9288_native_execute,@function\ngb9288_native_execute:\npushn %r3\nld.w %r0, %r6\nld.w %r14, [%r0]')
    # These addresses are stable through mapper changes and C bridges. A
    # native stack-relative word load does not need an EXT instruction.
    emit('.if GB_NATIVE_STACK_CACHE_ENABLED\nsub %sp, 40')
    emit('ext 4\nld.w %r11, [%r0]\nld.w [%sp+0], %r11\next 48\nld.w %r11, [%r11]\nld.w [%sp+4], %r11')
    emit('ext 20\nld.w %r11, [%r0]\nld.w [%sp+8], %r11')
    emit('.if GB_NATIVE_HRAM_STACK_ENABLED')
    arithmetic('add',11,128)
    emit('ld.w [%sp+36], %r11\n.endif')
    for symbol,(offset,condition) in stack_symbols.items():
        if condition:emit('.if '+condition)
        raw_address(11,symbol)
        emit(f'ld.w [%sp+{offset}], %r11')
        if condition:emit('.endif')
    emit('.endif')
    # Fast fetch leaves the saved decoded-page end slot free. Block templates
    # use that slot for WRAM even when ordinary handlers use the stack cache.
    emit('.if (GB_NATIVE_WRAM_CALLS_ENABLED && !GB_NATIVE_STACK_CACHE_ENABLED) || GB_NATIVE_BLOCKS_ENABLED\next 4\nld.w %r11, [%r0]\next 48\nld.w %r11, [%r11]\next 56\nld.w [%r0], %r11\n.endif')
    emit('ext 1\nld.ub %r1, [%r14]\nld.ub %r10, [%r14]')
    for reg,offset in [(2,2),(3,4),(4,6),(5,8),(6,10)]:emit(f'ext {offset}\nld.uh %r{reg}, [%r14]')
    emit('ext 48\nld.w %r8, [%r0]\next 8\nld.w %r7, [%r0]\next 12\nld.w %r9, [%r0]')
    emit('ext 40\nld.w %r11, [%r0]\ncmp %r11, 0\njreq .Lngb_cursor\njp .Lngb_exit_pc')
    emit('.Lngb_cursor:\ncmp %r8, 0\njreq .Lngb_exit_pc\n.if !GB_NATIVE_FAST_FETCH_ENABLED\nld.w %r14, %r8\next 32\nadd %r14, 0\n.endif\nld.w %r11, %r6')
    mask(11,255);emit('sll %r11, 3\nadd %r8, %r11')
    cache_pc()
    emit('.if GB_NATIVE_FAST_FETCH_ENABLED\njp .Lngb_fetch')
    emit('.Lngb_finish:\n.if GB_NATIVE_TIGHT_DISPATCH_ENABLED\nsub %r7, %r11')
    emit('.if GB_NATIVE_POST_STEP_EVENTS_ENABLED\n.if GB_NATIVE_DELAY_SLOTS_ENABLED\njrle.d .Lngb_timer\n.else\njrle .Lngb_timer_step\n.endif\n.else\n.if GB_NATIVE_DELAY_SLOTS_ENABLED\njrlt.d .Lngb_timer\n.else\njrlt .Lngb_timer_step\n.endif\n.endif\nsub %r9, 1\n.Lngb_after_budget:\njreq .Lngb_exit')
    emit('.Lngb_dispatch:\nld.w %r12, [%r8]\njp %r12\n.Lngb_fetch:\ncmp %r9, 0\njrne .Lngb_dispatch\njp .Lngb_exit\n.else')
    emit('sub %r9, 1\nsub %r7, %r11\n.if GB_NATIVE_EVENTS_ENABLED\njrlt .Lngb_timer\n.endif')
    emit('.Lngb_fetch:\ncmp %r9, 0\njreq .Lngb_exit\nld.w %r12, [%r8]\njp %r12\n.endif\n.else')
    emit('.Lngb_fetch:\ncmp %r9, 0\njreq .Lngb_exit\ncmp %r8, %r14\njruge .Lngb_decode\nld.w %r12, [%r8]\njp %r12')
    emit('.Lngb_finish:\nsub %r7, %r11\nsub %r9, 1\n.if GB_NATIVE_EVENTS_ENABLED\ncmp %r7, 0\njrlt .Lngb_timer\n.endif\njp .Lngb_fetch\n.endif')
    emit('.Lngb_finish_branch:\n.if GB_NATIVE_FAST_BRANCH_ENABLED')
    emit('ld.uh %r6, %r6\nsub %r7, %r11\njrle.d .Lngb_timer_pc\nsub %r9, 1\njreq .Lngb_exit_pc')
    emit('ld.w %r11, %r6\nsrl %r11, 8\next 44\nld.w %r12, [%r0]\ncmp %r11, %r12\njrne .Lngb_branch_page')
    emit('ext 48\nld.w %r8, [%r0]\nld.ub %r11, %r6\nsll %r11, 3\nadd %r8, %r11')
    cache_pc();emit('jp .Lngb_dispatch\n.else')
    emit('sub %r7, %r11\nsub %r9, 1');mask(6,65535)
    emit('.if GB_NATIVE_EVENTS_ENABLED\ncmp %r7, 0\n.if GB_NATIVE_POST_MEMORY_EVENTS_ENABLED\njrle .Lngb_timer_pc\n.else\njrlt .Lngb_timer_pc\n.endif\n.endif')
    emit('cmp %r9, 0\njreq .Lngb_exit_pc\nld.w %r11, %r6\nsrl %r11, 8\next 44\nld.w %r12, [%r0]\ncmp %r11, %r12\njrne .Lngb_decode_pc\next 48\nld.w %r8, [%r0]\nld.w %r11, %r6')
    mask(11,255);emit('sll %r11, 3\nadd %r8, %r11');cache_pc();emit('jp .Lngb_fetch\n.endif')
    emit('.if GB_NATIVE_EVENTS_ENABLED\n.if GB_NATIVE_TIGHT_DISPATCH_ENABLED\n.Lngb_timer_step:\nsub %r9, 1\n.endif\n.Lngb_timer:')
    emit('.if GB_NATIVE_RESIDENT_EVENTS_ENABLED\n'
         'ext 8\nld.w %r11, [%r0]\nsub %r11, %r7\next 16\nld.w [%r0], %r11\n'
         'ext 32\nld.w [%r0], %r9\npushn %r10\nld.w %r6, %r0\n'
         'call gb9288_native_linear_event_bridge\nld.w %r11, %r4\npopn %r10\n'
         'cmp %r11, 2\njreq .Lngb_timer_full\next 8\nld.w %r7, [%r0]\n'
         'cmp %r11, 0\njreq .Lngb_fetch\njp .Lngb_exit\n.Lngb_timer_full:\n.endif')
    pc_value(6);emit('.Lngb_timer_pc:');save_cpu()
    emit('ext 8\nld.w %r11, [%r0]\nsub %r11, %r7\next 16\nld.w [%r0], %r11\next 32\nld.w [%r0], %r9\nld.w %r6, %r0\ncall gb9288_native_event_bridge\njp .Lngb_reload\n.Lngb_boundary:\next 52\nld.w %r11, [%r0]\ncmp %r11, 0\njreq .Lngb_exit\next 8\nld.w %r13, [%r0]\nsub %r13, %r7')
    constant(11,0x80000080)
    emit('add %r13, %r11\next 8\nld.w [%r0], %r13\nld.w %r7, %r11\njp %r12\n.endif')
    emit('.Lngb_exit:');pc_value(6)
    emit('.Lngb_exit_pc:\next 52\nld.w %r11, [%r0]\ncmp %r11, 0\njreq .Lngb_return\ncmp %r9, 0\njreq .Lngb_return\next 36\nld.w %r11, [%r0]\ncmp %r11, 0\njrne .Lngb_return')
    emit('.Lngb_cold:');save_cpu()
    emit('ext 8\nld.w %r11, [%r0]\nsub %r11, %r7\next 16\nld.w [%r0], %r11\next 32\nld.w [%r0], %r9\nld.w %r6, %r0\ncall gb9288_native_cold_bridge')
    emit('jp .Lngb_reload\n.Lngb_decode:')
    pc_value(6);emit('.Lngb_decode_pc:')
    emit('.if GB_NATIVE_MAPPED_DECODE_ENABLED')
    # Check the same mapped-ROM page tag as the C decoder. A lazy entry in
    # the current page goes through C to decode instructions on demand.
    constant(12,0x8000)
    emit('cmp %r6, %r12\njruge .Lngb_decode_slow\nld.w %r11, %r6\nsrl %r11, 8\next 44\nld.w %r12, [%r0]\ncmp %r11, %r12\njreq .Lngb_decode_slow')
    emit('.Lngb_lookup_page:')
    emit('.if GB_NATIVE_PINNED_DECODE_PAGES_ENABLED\next 1\ncmp %r11, 0\n'
         '.if GB_NATIVE_PINNED_BANKS_ENABLED\njruge .Lngb_switch_page\n.else\njruge .Lngb_verify_map\n.endif')
    address(13,'gb_native_fixed_pages')
    emit('ld.w %r12, %r11\nsll %r12, 2\nadd %r13, %r12\nld.w %r8, [%r13]\nld.w %r12, %r8\nand %r12, 1')
    emit('jreq .Lngb_verify_map\nand %r8, -2\njp .Lngb_decode_commit')
    emit('.if GB_NATIVE_PINNED_BANKS_ENABLED\n.Lngb_switch_page:\next 72\nld.w %r13, [%r0]')
    compare_positive(13,63)
    emit('jrugt .Lngb_verify_map\nld.w %r12, %r13\nsll %r12, 6\nadd %r12, %r11\nsll %r12, 2')
    address(14,'gb_native_banked_pages')
    emit('add %r14, %r12\nld.w %r8, [%r14]\ncmp %r8, 0\njrne .Lngb_decode_commit\n.endif')
    emit('.Lngb_verify_map:\n.endif')
    emit('ld.w %r12, %r11\nsrl %r12, 4\nsll %r12, 2\next 4\nld.w %r13, [%r0]\nadd %r12, %r13\nld.w %r12, [%r12]\ncmp %r12, 0\njreq .Lngb_decode_slow')
    emit('.if GB_NATIVE_FIXED_DECODE_PAGES_ENABLED\next 1\ncmp %r11, 0\njruge .Lngb_decode_banked')
    address(13,'gb_native_fixed_pages')
    emit('ld.w %r12, %r11\nsll %r12, 2\nadd %r13, %r12\nld.w %r8, [%r13]\ncmp %r8, 0')
    emit('jreq .Lngb_decode_slow\njp .Lngb_decode_commit\n.Lngb_decode_banked:')
    emit('ext 72\nld.w %r13, [%r0]\n.else')
    emit('ld.w %r13, 0\next 1\ncmp %r11, 0\njrult .Lngb_decode_fixed\next 72\nld.w %r13, [%r0]\n.Lngb_decode_fixed:\n.endif')
    # The chosen bank has 64 slots after the regular 512-page cache.
    emit('.if GB_NATIVE_IDLE_SWITCH_DECODE_ENABLED\next 92\nld.w %r8, [%r0]\ncmp %r8, %r13\njrne .Lngb_other_bank\nld.w %r12, %r11')
    arithmetic('add',12,512-64)
    emit('jp .Lngb_banked_index\n.Lngb_other_bank:\n.endif')
    emit('ld.w %r12, %r13\nsll %r12, 4\nadd %r12, %r13\nadd %r12, %r11\next 76\nld.w %r14, [%r0]\nand %r12, %r14')
    emit('.if GB_NATIVE_FIXED_DECODE_PAGES_ENABLED\next 1\ncmp %r12, 0\njruge .Lngb_banked_index\ncmp %r14, 0\njreq .Lngb_banked_index\next 1\nadd %r12, 0\n.Lngb_banked_index:\n.endif\nsll %r12, 2')
    address(14,'gb_native_decoded_tags')
    emit('add %r14, %r12\nld.w %r14, [%r14]\nld.w %r8, %r13\nsll %r8, 7\nadd %r8, %r11\nadd %r8, 1\ncmp %r14, %r8\njrne .Lngb_decode_slow')
    # Four-byte tag offset times 520 gives the 260-entry page displacement.
    emit('ld.w %r8, %r12\nsll %r8, 9\nsll %r12, 3\nadd %r8, %r12\next 80\nld.w %r14, [%r0]\nadd %r8, %r14')
    emit('.Lngb_decode_commit:\next 44\nld.w [%r0], %r11\next 48\nld.w [%r0], %r8\nld.ub %r11, %r6\nsll %r11, 3\nadd %r8, %r11')
    cache_pc()
    emit('.if GB_NATIVE_FAST_BRANCH_ENABLED\njp .Lngb_dispatch\n.else\njp .Lngb_fetch\n.endif')
    # A completed branch already resolved and compared the page number.
    # Reuse it, while retaining the same mapping and tag checks for ROM.
    emit('.if GB_NATIVE_FAST_BRANCH_ENABLED\n.Lngb_branch_page:\next 2\ncmp %r11, 0\njrult .Lngb_lookup_page\n.endif')
    emit('.Lngb_decode_slow:\n.endif')
    save_cpu()
    emit('ext 8\nld.w %r11, [%r0]\nsub %r11, %r7\next 16\nld.w [%r0], %r11\next 32\nld.w [%r0], %r9\nld.w %r6, %r0\ncall gb9288_native_decode_bridge\n.Lngb_reload:')
    load_cpu();emit('ext 48\nld.w %r8, [%r0]\next 8\nld.w %r7, [%r0]\next 32\nld.w %r9, [%r0]')
    emit('cmp %r9, 0\njreq .Lngb_return')
    emit('ext 36\nld.w %r11, [%r0]\ncmp %r11, 0\njrne .Lngb_return\next 40\nld.w %r11, [%r0]\ncmp %r11, 0\njrne .Lngb_cold\njp .Lngb_cursor')
    emit('.Lngb_return:');save_cpu()
    emit('ext 8\nld.w %r11, [%r0]\nsub %r11, %r7\next 16\nld.w [%r0], %r11\next 12\nld.w %r4, [%r0]\nsub %r4, %r9')
    emit('.if GB_NATIVE_STACK_CACHE_ENABLED\nadd %sp, 40\n.endif\npopn %r3\nret')
    # A private scratch-only subroutine: all guest registers and R14 remain
    # resident. Reject epoch wrap before changing memory; C handles that rare
    # cache reset. R11=GB address, R12=value; return R11=success.
    def bump_video_epoch():
        emit('ld.w %r13, [%r12]\ncmp %r13, -1\njreq .Lvram_fail\nadd %r13, 1\nld.w [%r12], %r13')
    def publish_tile_group(*modes):
        # Turn the 256-byte VRAM group into a four-byte offset in either mode.
        emit('.if GB_WORLD_TILE_EPOCHS_ENABLED\nsrl %r11, 6');mask(11,60)
        address(12,'packed_world_tile_epochs');emit('add %r12, %r11')
        if 0 in modes:emit('ld.w [%r12], %r13')
        if modes==(0,1):
            address(13,'video_epoch');emit('ext 4\nld.w %r13, [%r13]')
        if 1 in modes:emit('ext 64\nld.w [%r12], %r13')
        emit('.if GB_WORLD_TILE_REPAIR_ENABLED')
        for mode in modes:
            unchanged=label()
            emit('ext 24\nld.w %r11, [%r0]\nsrl %r11, 4')
            mask(11,255)
            address(12,'packed_world_tile_runs')
            if mode:emit('add %r12, 8')
            emit(f'ld.w %r13, [%r12]\ncmp %r13, %r11\njreq {unchanged}\nld.w [%r12], %r11')
            emit('.if GB_WORLD_TILE_HISTORY_ENABLED\nsll %r13, 2')
            address(11,'packed_world_tile_history')
            if mode:arithmetic('add',11,1024)
            emit('add %r11, %r13\n.endif')
            address(13,'video_epoch')
            if mode:emit('ext 4')
            emit('ld.w %r13, [%r13]\nsub %r13, 1\next 4\nld.w [%r12], %r13')
            emit(f'.if GB_WORLD_TILE_HISTORY_ENABLED\nld.w [%r11], %r13\n.endif\n{unchanged}:')
        emit('.endif')
        emit('ext 24\nld.w %r11, [%r0]\n.endif')

    emit('.if GB_NATIVE_VRAM_ENABLED\n.Lngb_vram_store:');mask(11,8191)
    emit('ext 64\nld.w %r13, [%r0]\nadd %r13, %r11\nld.ub %r13, [%r13]\ncmp %r13, %r12\njreq .Lvram_success\next 24\nld.w [%r0], %r11\next 68\nld.w [%r0], %r12')
    draw_barrier('.Lvram_fail')
    emit('ext 24\nld.w %r11, [%r0]')
    constant(12,0x1800);emit('cmp %r11, %r12\njruge .Lvram_map');constant(12,0x800)
    emit('cmp %r11, %r12\njrult .Lvram_unsigned');constant(12,0x1000)
    emit('cmp %r11, %r12\njruge .Lvram_signed');address(12,'video_epoch')
    emit('ld.w %r13, [%r12]\ncmp %r13, -1\njreq .Lvram_fail\next 4\nld.w %r13, [%r12]\ncmp %r13, -1\njreq .Lvram_fail\nadd %r13, 1\next 4\nld.w [%r12], %r13\nld.w %r13, [%r12]\nadd %r13, 1\nld.w [%r12], %r13')
    publish_tile_group(0,1);emit('jp .Lvram_tile\n.Lvram_unsigned:')
    address(12,'video_epoch');emit('add %r12, 4')
    emit('.if GB_WORLD_TILE_EPOCHS_ENABLED');bump_video_epoch();publish_tile_group(1)
    emit('jp .Lvram_tile\n.else\njp .Lvram_one_epoch\n.endif\n.Lvram_signed:');address(12,'video_epoch')
    emit('.Lvram_one_epoch:');bump_video_epoch();publish_tile_group(0)
    emit('.Lvram_tile:\nsrl %r11, 1')
    address(12,'packed_tile_valid');emit('add %r12, %r11\nld.w %r13, 0\nld.b [%r12], %r13\njp .Lvram_write\n.Lvram_map:\nsrl %r11, 5');mask(11,63)
    emit('sll %r11, 2');address(12,'map_epoch')
    emit('add %r12, %r11\nld.w %r13, [%r12]\ncmp %r13, -1\njreq .Lvram_fail\nadd %r13, 1\nld.w [%r12], %r13\n.Lvram_write:\next 24\nld.w %r11, [%r0]\next 64\nld.w %r13, [%r0]\nadd %r13, %r11\next 68\nld.w %r12, [%r0]\nld.b [%r13], %r12\n.Lvram_success:\nld.w %r11, 1\nret\n.Lvram_fail:\nld.w %r11, 0\nret\n.endif')
    emit('.if GB_NATIVE_VRAM_COPY_LOOP_ENABLED\n.Lngb_vram_copy_loop:')
    copy_fallback='.Lngb_op_0a'
    emit('cmp %r9, 7');fail_if('ult',copy_fallback)
    compare_positive(7,52);fail_if('ule',copy_fallback)
    emit('ld.w %r11, %r4\nsrl %r11, 13\ncmp %r11, 4');fail_if('ne',copy_fallback)
    draw_barrier(copy_fallback,preceding_cycles=8)
    emit('ld.w %r11, %r2\nsrl %r11, 12\nsll %r11, 2\next 4\nld.w %r12, [%r0]\nadd %r12, %r11\nld.w %r12, [%r12]\ncmp %r12, 0')
    fail_if('eq',copy_fallback)
    emit('ld.w %r11, %r2');mask(11,4095)
    emit('add %r12, %r11\nld.ub %r12, [%r12]\nld.w %r11, %r4\ncall .Lngb_vram_store\ncmp %r11, 0')
    fail_if('eq',copy_fallback)
    for reg,op in [(2,'add'),(3,'sub'),(4,'add')]:
        emit(f'{op} %r{reg}, 1');mask(reg,65535)
    emit('ld.w %r1, %r3\nsrl %r1, 8\nld.ub %r11, %r3\nor %r1, %r11\njreq .Lngb_vram_copy_end\nld.w %r10, 0\next 4\nld.w %r6, [%r8]\nsub %r9, 6')
    finish(52,0,branch=True)
    emit('.Lngb_vram_copy_end:');constant(10,128);arithmetic('add',8,64)
    arithmetic('sub',7,48);arithmetic('sub',9,7);resume_after_budget()
    emit('.endif')
    begin(0,4);finish(4)
    for op,pair in [(1,2),(0x11,3),(0x21,4),(0x31,5)]:
        begin(op,12);immediate16();emit(f'ld.w %r{pair}, %r11');finish(12,3)
    for op,pair in [(3,2),(0x13,3),(0x23,4),(0x33,5)]:
        begin(op,8);emit(f'add %r{pair}, 1');mask(pair,65535);finish(8)
    for op,pair in [(0x0b,2),(0x1b,3),(0x2b,4)]:
        begin(op,8);emit(f'sub %r{pair}, 1');mask(pair,65535);finish(8)
    begin(0x3b,8);emit('sub %r5, 1');mask(5,65535);finish(8)
    for op,pair in [(9,2),(0x19,3),(0x29,4),(0x39,5)]:
        begin(op,8);emit(f'ld.w %r11, %r{pair}\nld.w %r12, %r4\nadd %r12, %r11\nxor %r11, %r4\nxor %r11, %r12\nsrl %r11, 7');mask(11,32)
        emit('ld.w %r13, %r12\nsrl %r13, 8\nsrl %r13, 4');mask(13,16);mask(10,143)
        emit('or %r10, %r11\nor %r10, %r13\nld.w %r4, %r12');mask(4,65535);finish(8)
    for reg in [0,1,2,3,4,5,7]:
        begin(6+reg*8,8);immediate();put8(reg);finish(8,2)
    for dest in range(8):
        for src in range(8):
            op=0x40+dest*8+src
            if op==0x76:continue
            begin(op,8 if 6 in (src,dest) else 4)
            if dest==src:
                finish(4)
                continue
            if dest==6:
                try_vram_store(4,src,8)
                emit('ld.w %r11, %r4')
                if src==7:
                    store_a(8)
                    continue
                write_pointer();emit('ld.w %r14, %r12');get8(src);emit('ld.b [%r14], %r11')
            elif dest==7:get8(src,1)
            elif src==7:put8(dest,1)
            else:get8(src);put8(dest)
            finish(8 if 6 in (src,dest) else 4)
    # Register INC/DEC. Leave 16-bit countdowns to the existing C accelerator.
    for reg in [0,1,2,3,4,5,7]:
        for decrement in [0,1]:
            begin(4+reg*8+decrement,4);get8(reg);emit(('sub' if decrement else 'add')+' %r11, 1');mask(11,255)
            address(12,'pgb_dec_flags' if decrement else 'pgb_inc_flags')
            emit('add %r12, %r11\nld.ub %r12, [%r12]');mask(10,31);emit('or %r10, %r12');put8(reg);finish(4)
    for op,decrement in [(0x34,False),(0x35,True)]:
        begin(op,12);emit('ld.w %r11, %r4');write_pointer();emit('ld.w %r14, %r12\nld.ub %r11, [%r14]')
        emit(('sub' if decrement else 'add')+' %r11, 1');mask(11,255)
        emit('ld.b [%r14], %r11');address(12,'pgb_dec_flags' if decrement else 'pgb_inc_flags')
        emit('add %r12, %r11\nld.ub %r12, [%r12]');mask(10,31);emit('or %r10, %r12');finish(12)
    begin(0x36,12);immediate();emit('ld.w %r14, %r11\nld.w %r11, %r4');write_pointer();emit('ld.b [%r12], %r14');finish(12,2)
    # Eight ALU groups: add, adc, sub, sbc, and, xor, or, compare.
    for group in range(8):
        for src in range(9):
            op=0x80+group*8+src if src<8 else 0xc6+group*8
            begin(op,8 if src in (6,8) else 4)
            if op in [0x97,0xbf]:
                if op==0x97:constant(1,0)
                constant(10,192);finish(4);continue
            if op==0xaf:
                constant(1,0);constant(10,128);finish(4);continue
            self_logical=src==7 and group in (4,6)
            if not self_logical:
                immediate() if src==8 else get8(src)
            if group in [4,5,6]:
                if not self_logical:emit(f'{["and","xor","or"][group-4]} %r1, %r11')
                zero_flags(1,10)
                if group==4:emit('ext 32\nor %r10, %r10')
            else:
                use_table=group in (0,2,7)
                if use_table:
                    # Both flag results fit in one byte. Keep the original
                    # operands until the lookup, including for compare.
                    emit('.if GB_NATIVE_ALU_TABLE_ENABLED\nld.w %r13, %r1\nsll %r13, 8\nor %r13, %r11')
                    address(12,'gb9288_native_alu_flags')
                    emit('add %r13, %r12\nld.ub %r12, [%r13]')
                    if group==0:emit('sll %r12, 4')
                    mask(12,240);mask(10,15);emit('or %r10, %r12')
                    if group!=7:
                        emit(f'{"sub" if group==2 else "add"} %r1, %r11');mask(1,255)
                    emit('.else')
                emit('ld.w %r12, %r1\nxor %r12, %r11\nld.w %r13, %r1')
                emit(('sub' if group in [2,3,7] else 'add')+' %r13, %r11')
                if group in [1,3]:
                    emit('ld.w %r11, %r10\nsrl %r11, 4');mask(11,1)
                    emit(('sub' if group==3 else 'add')+' %r13, %r11')
                emit('xor %r12, %r13\nsll %r12, 1');mask(12,32)
                emit('ld.w %r11, %r13\nsrl %r11, 4');mask(11,16);emit('or %r12, %r11');mask(10,15);emit('or %r10, %r12')
                if group in [2,3,7]:emit('ext 64\nor %r10, %r10')
                mask(13,255);zero_flags(13,11);emit('or %r10, %r11')
                if group!=7:emit('ld.w %r1, %r13')
                if use_table:emit('.endif')
            finish(8 if src in (6,8) else 4,2 if src==8 else 1)
    for op,pair,delta in [(0x0a,2,0),(0x1a,3,0),(0x2a,4,1),(0x3a,4,-1)]:
        begin(op,8);emit(f'ld.w %r11, %r{pair}');read_byte(1)
        if delta:emit(('add' if delta>0 else 'sub')+f' %r{pair}, 1');mask(pair,65535)
        finish(8)
    for op,pair,delta in [(2,2,0),(0x12,3,0),(0x22,4,1),(0x32,4,-1)]:
        begin(op,8);try_vram_store(pair,7,8,delta=delta);emit(f'ld.w %r11, %r{pair}')
        store_a(8,step_pair=pair,delta=delta)
    for op,write in [(0xfa,False),(0xea,True)]:
        begin(op,16);immediate16()
        if write:store_a(16,byte_count=3)
        else:
            read_byte(1);finish(16,3)
    for op,write,use_c in [(0xf0,False,False),(0xe0,True,False),(0xf2,False,True),(0xe2,True,True)]:
        begin(op,8 if use_c else 12)
        if use_c:emit('ld.w %r11, %r2');mask(11,255)
        else:immediate()
        if write:
            emit('ext 2\ncmp %r11, 0');fail_if('ult')
            emit('ext 3\ncmp %r11, -1');fail_if('eq')
        else:
            emit('cmp %r11, 4');fail_if('eq')
            emit('.if GB_NATIVE_TIMER_OVERFLOW_BATCH_ENABLED\ncmp %r11, 5')
            fail_if('eq');emit('.endif')
            io_ok=label();emit(f'cmp %r11, 16\njrult {io_ok}\next 1\ncmp %r11, 0');fail_if('ult');emit(io_ok+':')
            emit('.if GB_NATIVE_LCD_EVENT_BATCH_ENABLED')
            for offset in (0x41,0x44):
                emit(f'ext 1\ncmp %r11, {offset&63}');fail_if('eq')
            emit('.endif')
        hram_base(12);emit('add %r12, %r11')
        emit('ld.b [%r12], %r1' if write else 'ld.ub %r1, [%r12]')
        finish(8 if use_c else 12,1 if use_c else 2)
    # Branches. Preserve the short LY polling pattern for the C accelerator.
    for op,condition in [(0x18,None),(0x20,'nz'),(0x28,'z'),(0x30,'nc'),(0x38,'c')]:
        begin(op,12);immediate()
        if condition:constant(12,250);emit('cmp %r11, %r12');fail_if('eq')
        if condition:
            taken=label();branch_if_guest(condition,taken)
            finish(8,2);emit(taken+':')
        pc_value(6);emit('ld.b %r11, %r11\nadd %r6, %r11');finish(12,2,branch=True)
    for op,condition in [(0xc3,None),(0xc2,'nz'),(0xca,'z'),(0xd2,'nc'),(0xda,'c')]:
        begin(op,16);immediate16()
        if condition:
            taken=label();branch_if_guest(condition,taken)
            finish(12,3);emit(taken+':')
        emit('ld.w %r6, %r11');finish(16,0)
    begin(0xe9,4);emit('ld.w %r6, %r4');finish(4,0)
    begin(0xf9,8);emit('ld.w %r5, %r4');finish(8)
    for op,dest,cycles in [(0xe8,5,16),(0xf8,4,12)]:
        begin(op,cycles);immediate()
        emit('ld.b %r11, %r11\nld.w %r12, %r5\nadd %r12, %r11')
        stack_offset_flags(12)
        emit(f'ld.w %r{dest}, %r12');mask(dest,65535);finish(cycles,2)
    for op,pair in [(0xc5,2),(0xd5,3),(0xe5,4),(0xf5,None)]:
        begin(op,16);push_pointers()
        if pair:
            emit(f'ld.w %r11, %r{pair}\nsrl %r11, 8\nld.b [%r14], %r11\nld.w %r11, %r{pair}')
            mask(11,255);emit('ld.b [%r12], %r11')
        else:emit('ld.b [%r14], %r1\nld.w %r11, %r10');mask(11,240);emit('ld.b [%r12], %r11')
        emit('sub %r5, 2');mask(5,65535);finish(16)
    for op,pair in [(0xc1,2),(0xd1,3),(0xe1,4),(0xf1,None)]:
        begin(op,12);pop_value()
        if pair:emit(f'ld.w %r{pair}, %r11')
        else:emit('ld.w %r12, %r11');mask(12,240);mask(10,15);emit('or %r10, %r12\nld.w %r1, %r11\nsrl %r1, 8')
        finish(12)
    for op,condition in [(0xc9,None),(0xc0,'nz'),(0xc8,'z'),(0xd0,'nc'),(0xd8,'c')]:
        cycles=20 if condition else 16
        begin(op,cycles)
        terminal_entries[op]=handlers[op]+'_checked';emit(terminal_entries[op]+':')
        taken_condition(condition,8,1)
        hram=label();ready=label();fallback=label()
        emit('.if GB_NATIVE_CALL_STACK_ENABLED');call_stack(0,hram)
        emit(ready+':')
        emit('ld.ub %r6, [%r12]+\nld.ub %r11, [%r12]\nsll %r11, 8\nor %r6, %r11\nadd %r5, 2')
        finish(cycles,0)
        emit(f'{hram}:\n.if GB_NATIVE_HRAM_STACK_ENABLED')
        hram_stack_pair(0,fallback)
        emit(f'ext 1\nand %r13, %r12\njrne {ready}')
        emit('ld.uh %r6, [%r12]\nadd %r5, 2')
        finish(cycles,0)
        emit(f'.endif\n{fallback}:\n.endif')
        pop_value();emit('ld.w %r6, %r11');finish(cycles,0)
    for op,condition in [(0xcd,None),(0xc4,'nz'),(0xcc,'z'),(0xd4,'nc'),(0xdc,'c')]:
        begin(op,24)
        terminal_entries[op]=handlers[op]+'_checked';emit(terminal_entries[op]+':')
        taken_condition(condition,12,3)
        hram=label();ready=label();fallback=label()
        emit('.if GB_NATIVE_CALL_STACK_ENABLED');call_stack(-2,hram)
        emit(ready+':')
        # Load the immutable destination after writing the return address.
        # The established WRAM span cannot wrap the guest stack pointer.
        pc_value(6);emit('add %r6, 3\nld.b [%r12]+, %r6\nsrl %r6, 8\nld.b [%r12], %r6\nsub %r5, 2\next 4\nld.w %r6, [%r8]')
        finish(24,0)
        emit(f'{hram}:\n.if GB_NATIVE_HRAM_STACK_ENABLED')
        hram_stack_pair(-2,fallback)
        emit(f'ext 1\nand %r13, %r12\njrne {ready}')
        pc_value(6);emit('add %r6, 3\nld.h [%r12], %r6\nsub %r5, 2\next 4\nld.w %r6, [%r8]')
        finish(24,0)
        emit(f'.endif\n{fallback}:\n.endif')
        immediate16();emit('ext 24\nld.w [%r0], %r11');push_pointers()
        pc_value(11);emit('add %r11, 3');mask(11,65535)
        emit('ld.w %r13, %r11\nsrl %r13, 8\nld.b [%r14], %r13\nld.b [%r12], %r11\nsub %r5, 2');mask(5,65535)
        emit('ext 24\nld.w %r6, [%r0]');finish(24,0)
    for target in range(0,64,8):
        begin(0xc7+target,16);push_pointers();pc_value(11);emit('add %r11, 1');mask(11,65535)
        emit('ld.w %r13, %r11\nsrl %r13, 8\nld.b [%r14], %r13\nld.b [%r12], %r11\nsub %r5, 2');mask(5,65535)
        constant(6,target);finish(16,0)
    for op,kind in [(7,'rlc'),(0x0f,'rrc'),(0x17,'rl'),(0x1f,'rr')]:
        begin(op,4);emit('ld.w %r11, %r1')
        if kind.startswith('rl'):
            emit('srl %r11, 7\nsll %r1, 1');mask(1,255)
            if kind=='rlc':emit('or %r1, %r11')
            else:emit('srl %r10, 4');mask(10,1);emit('or %r1, %r10')
        else:
            mask(11,1);emit('srl %r1, 1')
            if kind=='rrc':emit('ld.w %r12, %r11\nsll %r12, 7\nor %r1, %r12')
            else:mask(10,16);emit('sll %r10, 3\nor %r1, %r10')
        emit('ld.w %r10, %r11\nsll %r10, 4');finish(4)
    begin(0x2f,4);constant(11,255);emit('xor %r1, %r11\next 96\nor %r10, %r10');finish(4)
    for op,toggle in [(0x37,False),(0x3f,True)]:
        begin(op,4);mask(10,159 if toggle else 143)
        if toggle:emit('xor %r10, 16')
        else:emit('or %r10, 16')
        finish(4)
    begin(0xcb,16);immediate();emit('sll %r11, 2');address(12,'gb9288_native_cb_dispatch')
    emit('add %r12, %r11\nld.w %r12, [%r12]\njp %r12')
    # Concatenate frequently executed non-control instructions. Every member
    # commits its own PC, cycle and budget changes before a possible RAM/I/O
    # guard exit, so a partial block remains an ordinary instruction boundary.
    starts=[i for i,line in enumerate(out) if re.fullmatch(r'\.Lngb_op_[0-9a-f]+:',line)]
    bodies={}
    for j,start in enumerate(starts):
        end=starts[j+1] if j+1<len(starts) else len(out);op=int(out[start][9:-1],16)
        body=out[start:end];assert body[3].startswith('jp .Lngb_event_stub_'),body[:5];bodies[op]=body[5+(handlers[op] in post_entries):]
    cb_handlers=[];cb_bodies={}
    for cb in range(256):
        group=cb>>6;kind=(cb>>3)&7;reg=cb&7;cycles=(12 if group==1 else 16) if reg==6 else 8
        target=f'.Lngb_cb_{cb:02x}';cb_handlers.append(target);start=len(out);emit(target+':')
        event_guard(cycles,target,post=True,memory=reg==6)
        if reg==6 and group!=1:
            emit('ld.w %r11, %r4');write_pointer();emit('ld.w %r14, %r12\nld.ub %r11, [%r14]')
        else:get8(reg)
        if group==0:
            if kind in [0,2,4]:
                emit('ld.w %r12, %r11\nsrl %r12, 7\nsll %r11, 1');mask(11,255)
                if kind==0:emit('or %r11, %r12')
                elif kind==2:emit('ld.w %r13, %r10\nsrl %r13, 4');mask(13,1);emit('or %r11, %r13')
            elif kind in [1,3,5,7]:
                emit('ld.w %r12, %r11');mask(12,1)
                if kind==5:emit('ld.w %r13, %r11');mask(13,128)
                emit('srl %r11, 1')
                if kind==1:emit('ld.w %r13, %r12\nsll %r13, 7\nor %r11, %r13')
                elif kind==3:emit('ld.w %r13, %r10');mask(13,16);emit('sll %r13, 3\nor %r11, %r13')
                elif kind==5:emit('or %r11, %r13')
            else:
                emit('ld.w %r12, %r11\nsrl %r12, 4\nsll %r11, 4');mask(11,255);emit('or %r11, %r12');constant(12,0)
            zero_flags(11,10);emit('sll %r12, 4\nor %r10, %r12')
        elif group==1:
            if kind:emit(f'srl %r11, {kind}')
            mask(11,1);zero_flags(11,12);mask(10,31);emit('or %r10, %r12\next 32\nor %r10, %r10')
        elif group==2:mask(11,255^(1<<kind))
        else:
            if 1<<kind>31:emit(f'ext {(1<<kind)>>6}')
            value=1<<kind;emit(f'or %r11, {(value&63)-64 if value&32 else value&63}')
        if group!=1:
            if reg==6:emit('ld.b [%r14], %r11')
            else:put8(reg)
        finish(cycles,2)
        cb_bodies[cb]=(out[start+5+(target in post_entries):],cycles)
    def quotient(source,divisor,minus_one=False):
        # Exact unsigned reciprocal division: ceil(2**32/d) can overestimate
        # by one. Compare q*d with n and correct; n here is a cycle/budget
        # bound, so q*d fits 32 bits. Keep the decoded-page end in R14.
        emit(f'ld.w %r13, %r{source}')
        if minus_one:emit('sub %r13, 1')
        if divisor&(divisor-1)==0:
            emit('ld.w %r11, %r13');emit(f'srl %r11, {divisor.bit_length()-1}');return
        constant(12,((1<<32)+divisor-1)//divisor)
        emit('mltu.w %r13, %r12\nld.w %r11, %ahr');constant(12,divisor)
        emit('mltu.w %r11, %r12\nld.w %r12, %alr\ncmp %r12, %r13')
        exact=label();emit(f'jrule {exact}\nsub %r11, 1\n{exact}:')
    # Consecutive side-effect-free LDH reads overwrite A. The decoder supplies
    # every pointer in the run; consume only the prefix before the next event
    # and CPU budget boundary, and read its last operand.
    emit('.if GB_NATIVE_IO_CHAINS_ENABLED\n.Lngb_io_chain:\next 24\nld.w [%r0], %r11\ncmp %r9, 3');fail_if('ult','.Lngb_ptr_f0')
    emit('ext 0\ncmp %r7, -28');fail_if('ule','.Lngb_ptr_f0')
    quotient(7,12,True)
    emit('ext 24\nld.w %r12, [%r0]\ncmp %r11, %r12');within=label();emit(f'jrule {within}\nld.w %r11, %r12\n{within}:\ncmp %r11, %r9')
    within=label();emit(f'jrule {within}\nld.w %r11, %r9\n{within}:\nld.w %r13, %r11\nsub %r13, 1\nsll %r13, 4\nadd %r13, %r8\next 4\nld.w %r12, [%r13]\nld.ub %r1, [%r12]')
    emit('.if !GB_NATIVE_CURSOR_PC_ENABLED\nld.w %r12, %r11\nsll %r12, 1\nadd %r6, %r12\n.endif')
    emit('ld.w %r12, %r11\nsll %r12, 4\nadd %r8, %r12\nld.w %r12, %r11\nsll %r12, 3\nld.w %r13, %r11\nsll %r13, 2\nadd %r12, %r13\nsub %r7, %r12\nsub %r9, %r11\njp .Lngb_fetch')
    for n in range(3,33):
        emit(f'.Lngb_io_chain_{n}:');constant(11,n);emit('jp .Lngb_io_chain')
    emit('.endif')
    delay16=[];delay8=[None]*8
    for nops in range(9):
        for pair in range(2,5):
            index=nops*3+pair-2;target=f'.Lngb_delay16_{index}';delay16.append(target);cycles=28+4*nops;steps=4+nops
            fallback=handlers[0x0b+(pair-2)*16];emit(target+':')
            emit(f'cmp %r9, {steps}');fail_if('ult',fallback)
            if cycles>31:emit(f'ext {cycles>>6}')
            emit(f'cmp %r7, {(cycles&63)-64 if cycles&32 else cycles&63}');fail_if('ule',fallback)
            quotient(7,cycles,True);emit('ext 24\nld.w [%r0], %r11');quotient(9,steps)
            emit('ext 24\nld.w %r12, [%r0]\ncmp %r11, %r12');within=label();emit(f'jrule {within}\nld.w %r11, %r12\n{within}:')
            emit(f'ld.w %r12, %r{pair}\nsub %r12, 1');mask(12,65535)
            emit('cmp %r11, %r12');within=label();emit(f'jrule {within}\nld.w %r11, %r12\n{within}:\ncmp %r11, 0');fail_if('eq',fallback)
            emit(f'sub %r{pair}, %r11');mask(pair,65535)
            emit(f'ld.w %r1, %r{pair}\nsrl %r1, 8\nld.w %r12, %r{pair}');mask(12,255);emit('or %r1, %r12');constant(10,0)
            constant(12,cycles);emit('mltu.w %r11, %r12\nld.w %r13, %alr\nsub %r7, %r13')
            constant(12,steps);emit('mltu.w %r11, %r12\nld.w %r13, %alr\nsub %r9, %r13');resume_after_budget()
    for reg in [0,1,2,3,4,5,7]:
        target=f'.Lngb_delay8_{reg}';delay8[reg]=target;fallback=handlers[5+reg*8];emit(target+':')
        emit('cmp %r9, 2');fail_if('ult',fallback);emit('cmp %r7, 16');fail_if('ule',fallback)
        emit('ld.w %r11, %r7\nsub %r11, 1\nsrl %r11, 4\nld.w %r12, %r9\nsrl %r12, 1\ncmp %r11, %r12')
        within=label();emit(f'jrule {within}\nld.w %r11, %r12\n{within}:\next 24\nld.w [%r0], %r11');get8(reg)
        emit('sub %r11, 1');mask(11,255);emit('ext 24\nld.w %r12, [%r0]\ncmp %r12, %r11')
        within=label();emit(f'jrule {within}\nld.w %r12, %r11\n{within}:\ncmp %r12, 0');fail_if('eq',fallback)
        emit('ext 24\nld.w [%r0], %r12');get8(reg);emit('ext 24\nld.w %r12, [%r0]\nsub %r11, %r12');mask(11,255)
        address(12,'pgb_dec_flags');emit('add %r12, %r11\nld.ub %r12, [%r12]');mask(10,31);emit('or %r10, %r12');put8(reg)
        emit('ext 24\nld.w %r11, [%r0]\nld.w %r12, %r11\nsll %r11, 4\nsll %r12, 1\nsub %r7, %r11\nsub %r9, %r12');resume_after_budget()
    # The ROM decoder can resolve immutable RAM/I/O addresses once. These
    # variants use a host pointer as the operand; dynamic banked ROM and I/O
    # with side effects retain the ordinary handler and raw immediate.
    pointer_ops=[0xf0,0xe0,0xfa,0xea];pointer_handlers={}
    ordinary_bodies=bodies.copy()
    for op in pointer_ops:
        pointer_handlers[op]=f'.Lngb_ptr_{op:02x}'
        start=len(out);emit(pointer_handlers[op]+':')
        target=pointer_handlers[op]
        event_guard(cycle_counts[op],target,post=True,memory=True)
        emit('ext 4\nld.w %r11, [%r8]')
        emit('ld.b [%r11], %r1' if op in [0xe0,0xea] else 'ld.ub %r1, [%r11]')
        finish(cycle_counts[op],LENGTHS[op]);bodies[op]=out[start+6:]
    emit('.if GB_NATIVE_WRAM_ADD_STORE_ENABLED\n.Lngb_wram_add_store:')
    # LD A,(nn); ADD A,(HL); LD (HL+),A. The decoded operand points to WRAM.
    emit('cmp %r9, 3\njrult .Lngb_wram_add_store_load')
    compare_positive(7,32)
    emit('jrle .Lngb_wram_add_store_load\nld.w %r11, %r4')
    arithmetic('sub',11,0xc000)
    compare_positive(11,0x2000)
    emit('jruge .Lngb_wram_add_store_load')
    wram_base(12)
    emit('add %r12, %r11\next 4\nld.w %r11, [%r8]\nld.ub %r1, [%r11]\nld.ub %r13, [%r12]')
    emit('ld.w %r14, %r1\nsll %r14, 8\nor %r14, %r13')
    address(11,'gb9288_native_alu_flags')
    emit('add %r14, %r11\nld.ub %r11, [%r14]\nsll %r11, 4')
    mask(11,240);mask(10,15)
    emit('or %r10, %r11\nadd %r1, %r13')
    mask(1,255)
    emit('ld.b [%r12], %r1\nadd %r4, 1');advance_pc(5)
    emit('add %r8, 40\nsub %r7, 32\nsub %r9, 3')
    resume_after_budget()
    emit('.Lngb_wram_add_store_load:\njp .Lngb_ptr_fa\n.endif')
    emit('.if GB_NATIVE_IO_ADDS_COPY_ENABLED\n.Lngb_io_adds_copy:')
    io_copy_fallback='.Lngb_io_adds_copy_fallback'
    emit(f'cmp %r9, 11\njrult {io_copy_fallback}')
    compare_positive(7,88)
    emit(f'jrle {io_copy_fallback}\nld.w %r13, %r3')
    arithmetic('sub',13,0xc000)
    compare_positive(13,0x2000)
    emit(f'jruge {io_copy_fallback}\nld.w %r11, %r4');mask(11,4095)
    compare_positive(11,4095)
    emit(f'jreq {io_copy_fallback}\nld.w %r12, %r4\nsrl %r12, 12\nsll %r12, 2\next 4\nld.w %r14, [%r0]\nadd %r12, %r14\nld.w %r12, [%r12]\ncmp %r12, 0\njreq {io_copy_fallback}')
    emit('add %r12, %r11');wram_base(13);arithmetic('sub',13,0xc000)
    # The earlier additions' flags are overwritten. Read the second source byte
    # after the first store, including when the two guest ranges overlap.
    emit('ext 4\nld.w %r14, [%r8]\nld.ub %r1, [%r14]\next 20\nld.w %r11, [%r8]\nadd %r1, %r11')
    emit('ld.ub %r11, [%r12]+\nadd %r1, %r11\nld.w %r14, %r13\nadd %r14, %r3\nld.b [%r14], %r1\nadd %r4, 1')
    emit('ext 60\nld.w %r14, [%r8]\nld.ub %r1, [%r14]\next 76\nld.w %r11, [%r8]\nadd %r1, %r11\nld.ub %r1, %r1')
    emit('ld.ub %r11, [%r12]\nld.w %r14, %r1\nsll %r14, 8\nor %r14, %r11\nadd %r1, %r11\nld.ub %r1, %r1')
    address(12,'gb9288_native_alu_flags')
    emit('add %r14, %r12\nld.ub %r14, [%r14]\nand %r14, 1\nsll %r14, 4\nand %r10, 15\nor %r10, %r14')
    # Only the second INC determines Z, N and H. C comes from the ADD.
    emit('ld.ub %r14, %r3\nadd %r14, 1\nld.ub %r14, %r14');mask(3,0xff00)
    emit('add %r13, %r3\nadd %r13, %r14\nld.b [%r13], %r1\nadd %r14, 1\nld.ub %r14, %r14\nor %r3, %r14')
    address(12,'pgb_inc_flags')
    emit('add %r12, %r14\nld.ub %r12, [%r12]\nor %r10, %r12');advance_pc(15)
    arithmetic('add',8,120);arithmetic('sub',7,88);arithmetic('sub',9,11);resume_after_budget()
    emit(f'{io_copy_fallback}:\njp .Lngb_ptr_f0\n.endif')
    emit('.if GB_NATIVE_DEFERRED_DRAW_ENABLED')
    for op in (0xe0,0xea):
        target=f'.Lngb_ptr_scroll_{op:02x}'
        emit(target+':')
        event_guard(cycle_counts[op],target,post=True,memory=True,enabled='GB_NATIVE_DEFERRED_DRAW_ENABLED')
        unchanged=label()
        emit(f'ext 4\nld.w %r11, [%r8]\nld.ub %r12, [%r11]\ncmp %r12, %r1\njreq {unchanged}')
        draw_barrier('.Lngb_exit')
        emit(f'ld.b [%r11], %r1\n{unchanged}:')
        finish(cycle_counts[op],LENGTHS[op])
    emit('.endif')
    emit('.if GB_NATIVE_JOYPAD_ENABLED')
    def joypad_value(tag=None):
        # Match the portable core, using the current input byte rather than
        # an input value cached when the instruction was decoded.
        direction,store=(f'{tag}_direction',f'{tag}_store') if tag else (label(),label())
        emit('ext 4\nld.w %r11, [%r8]\nld.ub %r11, [%r11]\nld.w %r12, %r1\nand %r12, 16')
        emit(f'jreq {direction}\nand %r11, 15\njp {store}\n{direction}:\nsrl %r11, 4\n{store}:')
        emit('or %r11, %r1\next 3\nor %r11, 0');hram_base(12);emit('ld.b [%r12], %r11')

    for op in (0xe0,0xea):
        target=f'.Lngb_joypad_{op:02x}'
        emit(target+':')
        event_guard(cycle_counts[op],target,post=True,memory=True,enabled='GB_NATIVE_JOYPAD_ENABLED')
        joypad_value()
        finish(cycle_counts[op],LENGTHS[op])
        # Repeated JOYP reads following a selection all see the same latch.
        # Keep their original timing and stop before the next CPU event.
        for reads in (6,10):
            cycles=cycle_counts[op]+12*reads
            length=LENGTHS[op]+2*reads
            tag=f'{target}_read_{reads}'
            fallback=f'{tag}_fallback'
            emit(f'{tag}:\ncmp %r9, {1+reads}\njrult {fallback}')
            compare_positive(7,cycles);emit(f'jrle {fallback}')
            joypad_value(tag)
            emit('ld.w %r1, %r11');advance_pc(length);arithmetic('add',8,length*8)
            arithmetic('sub',7,cycles);arithmetic('sub',9,1+reads);resume_after_budget()
            emit(f'{fallback}:')
            if reads==10:emit(f'jp {target}_read_6')
            else:emit(f'.if GB_NATIVE_POST_MEMORY_EVENTS_ENABLED\njp {post_entries[target]}\n.else\njp {target}\n.endif')
    emit('.endif')
    emit('.if GB_NATIVE_MBC3_BANK_ENABLED\n.Lngb_ptr_mbc3:')
    event_guard(16,'.Lngb_ptr_mbc3',enabled='GB_NATIVE_MBC3_BANK_ENABLED')
    # Standard MBC3 selects a 7-bit bank and maps zero to one before applying
    # the cartridge size mask. Commit both mapping views only if it is cached.
    emit('ld.w %r11, %r1');mask(11,127)
    emit('cmp %r11, 0\njrne .Lmbc3_nonzero\nld.w %r11, 1\n.Lmbc3_nonzero:')
    emit('ext 4\nld.w %r12, [%r8]\nand %r11, %r12')
    def rom_bank_map_pointer(fallback):
        address(12,'bank_map')
        emit('ld.w %r13, %r11\nsll %r13, 2\nadd %r12, %r13\nld.w %r13, [%r12]\ncmp %r13, 0')
        fail_if('eq',fallback)
    def rom_bank_commit_mapping():
        emit('ext 28\nld.w %r12, [%r0]\next 36\nld.h [%r12], %r11\next 72\nld.w [%r0], %r11')
        emit('ext 4\nld.w %r12, [%r0]\nadd %r12, 16\nld.w [%r12]+, %r13')
        constant(11,4096)
        for i in range(3):emit('add %r13, %r11\nld.w [%r12]'+('+' if i<2 else '')+', %r13')
    rom_bank_map_pointer('.Lngb_exit')
    rom_bank_commit_mapping()
    finish(16,3)
    emit('.if GB_NATIVE_MBC1_BANK_ENABLED\n.Lngb_ptr_mbc1:')
    event_guard(16,'.Lngb_ptr_mbc1',enabled='GB_NATIVE_MBC1_BANK_ENABLED')
    emit('ld.w %r11, %r1\nand %r11, 31\njrne .Lmbc1_nonzero\nld.w %r11, 1\n.Lmbc1_nonzero:')
    emit('ext 4\nld.w %r12, [%r8]\nand %r11, %r12')
    rom_bank_map_pointer('.Lngb_exit')
    rom_bank_commit_mapping()
    finish(16,3)
    def mapper_leaf_guard(clocks):
        hram,ready=(label() for _ in range(2))
        emit('cmp %r9, 4');fail_if('ult')
        compare_positive(7,clocks);fail_if('ule')
        call_stack(-2,hram)
        emit(f'jp {ready}\n{hram}:\n.if GB_NATIVE_HRAM_STACK_ENABLED')
        hram_stack_pair(-2,'.Lngb_exit')
        emit(f'.else\njp .Lngb_exit\n.endif\n{ready}:\nld.w %r14, %r12')
    def mapper_leaf_return(clocks):
        emit('ld.w %r12, %r14');store_return_address(3);advance_pc(3)
        emit('add %r8, 24');arithmetic('sub',7,clocks)
        emit('sub %r9, 4');resume_after_budget()
    emit('.Lngb_mapper_leaf_constant:')
    mapper_leaf_guard(64)
    emit('ext 4\nld.w %r11, [%r8]\nld.ub %r11, %r11')
    rom_bank_map_pointer('.Lngb_exit')
    rom_bank_commit_mapping()
    emit('ext 4\nld.w %r1, [%r8]\nsrl %r1, 8')
    mapper_leaf_return(64)
    emit('.Lngb_mapper_leaf_mbc1:\nld.w %r13, 31\njp .Lngb_mapper_leaf_mirror')
    emit('.Lngb_mapper_leaf_mbc3:');constant(13,127)
    emit('.Lngb_mapper_leaf_mirror:')
    mapper_leaf_guard(72)
    # The mirror must not overwrite a CALL return byte. Leave all stack and
    # mapper effects to the original instructions on an alias or a cold bank.
    emit('ext 4\nld.w %r11, [%r8]\nsrl %r11, 8')
    arithmetic('add',11,0xc002)
    emit('sub %r11, %r5\ncmp %r11, 1');fail_if('ule')
    emit('and %r13, %r1\njrne .Lngb_mapper_leaf_nonzero\nld.w %r13, 1\n.Lngb_mapper_leaf_nonzero:')
    emit('ext 4\nld.ub %r11, [%r8]\nand %r11, %r13')
    rom_bank_map_pointer('.Lngb_exit')
    rom_bank_commit_mapping()
    wram_base(12)
    emit('ext 4\nld.w %r11, [%r8]\nsrl %r11, 8\nadd %r12, %r11\nld.b [%r12], %r1')
    mapper_leaf_return(72)
    emit('.endif')
    def mbc3_wrapper_guard(steps,cycles,push,fallback):
        emit(f'cmp %r9, {steps}');fail_if('ult',fallback)
        compare_positive(7,cycles);fail_if('ule',fallback)
        emit('ld.w %r11, %r5');arithmetic('sub',11,0xc000+4*push)
        compare_positive(11,0x1ffc);fail_if('ugt',fallback)
        wram_base(14);emit('add %r14, %r11')
    def mbc3_wrapper_mirror():
        emit('ext 4\nld.w %r11, [%r8]');mask(11,255)
        hram_base(13);emit('add %r13, %r11')
    emit('.Lngb_mbc3_wrapper_call:')
    mbc3_wrapper_guard(6,88,1,'.Lngb_op_f0')
    emit('ext 4\nld.w %r11, [%r8]\nsrl %r11, 8');mask(11,255)
    rom_bank_map_pointer('.Lngb_op_f0')
    rom_bank_commit_mapping()
    mbc3_wrapper_mirror()
    emit('ld.ub %r11, [%r13]\next 3\nld.b [%r14], %r11\nld.w %r12, %r10')
    mask(12,240)
    emit('ext 2\nld.b [%r14], %r12')
    pc_value(11)
    emit('add %r11, 13\nld.b [%r14]+, %r11\nsrl %r11, 8\nld.b [%r14], %r11\next 4\nld.w %r6, [%r8]\nsrl %r6, 8\nld.w %r1, %r6')
    mask(1,255)
    emit('ld.b [%r13], %r1\nsrl %r6, 8\nsub %r5, 4\nsub %r9, 5')
    finish(88,0,branch=True)
    emit('.Lngb_mbc3_wrapper_return:')
    mbc3_wrapper_guard(4,56,0,'.Lngb_op_f1')
    emit('ext 1\nld.ub %r11, [%r14]');mask(11,127)
    emit('cmp %r11, 0\njrne .Lmbc3_wrapper_nonzero\nld.w %r11, 1\n.Lmbc3_wrapper_nonzero:')
    emit('ext 4\nld.w %r12, [%r8]\nsrl %r12, 8\nand %r11, %r12')
    rom_bank_map_pointer('.Lngb_op_f1')
    rom_bank_commit_mapping()
    mbc3_wrapper_mirror()
    emit('ld.ub %r12, [%r14]+\nld.ub %r1, [%r14]+');mask(12,240);mask(10,15)
    emit('or %r10, %r12')
    emit('ld.b [%r13], %r1\nld.ub %r6, [%r14]+\nld.ub %r11, [%r14]\nsll %r11, 8\nor %r6, %r11\nadd %r5, 4\nsub %r9, 3')
    finish(56,0,branch=True)
    emit('.endif')
    def bit_reader_transform():
        # R11 is the counter address, R12 its current byte, R13 the packed
        # operand and R14 the start of WRAM. Only A and F are changed.
        emit('sub %r12, 1\nld.b [%r11], %r12\nld.w %r11, %r13\nsrl %r11, 13')
        mask(11,8191)
        emit('add %r11, %r14\nld.ub %r1, [%r11]\nld.w %r12, %r1\nsrl %r12, 7\nsll %r1, 1\nor %r1, %r12')
        mask(1,255)
        emit('ld.b [%r11], %r1\nsrl %r13, 26\nld.w %r12, 1\nsll %r12, %r13\nand %r1, %r12')
        zero_flags(1,10);constant(11,32);emit('or %r10, %r11')
    emit('.if GB_NATIVE_BIT_READER_ENABLED\n.Lngb_bit_reader:')
    compare_positive(9,9);fail_if('ult','.Lngb_bit_reader_load')
    compare_positive(7,108);fail_if('ule','.Lngb_bit_reader_load')
    emit('ld.w %r11, %r5');arithmetic('sub',11,0xc000);compare_positive(11,0x1ffe)
    fail_if('ugt','.Lngb_bit_reader_load')
    wram_base(14);emit('ext 4\nld.w %r13, [%r8]\nld.w %r11, %r13')
    mask(11,8191)
    emit('add %r11, %r14\nld.ub %r12, [%r11]\ncmp %r12, 1')
    fail_if('eq','.Lngb_bit_reader_load')
    bit_reader_transform()
    # Read the return address after the writes, including if it aliases
    # either of the updated WRAM bytes.
    emit('ld.w %r12, %r5');arithmetic('sub',12,0xc000)
    emit('add %r12, %r14\nld.ub %r6, [%r12]+\nld.ub %r11, [%r12]\nsll %r11, 8\nor %r6, %r11\nadd %r5, 2\nsub %r9, 8')
    finish(108,0)
    emit('.Lngb_bit_reader_load:')
    event_guard(16,'.Lngb_bit_reader_load',enabled='GB_NATIVE_BIT_READER_ENABLED')
    emit('ext 4\nld.w %r11, [%r8]');mask(11,8191)
    wram_base(12);emit('add %r12, %r11\nld.ub %r1, [%r12]')
    finish(16,3)
    emit('.if GB_NATIVE_BIT_READER_CALL_ENABLED\n.Lngb_bit_reader_call:')
    emit('ld.w %r12, %r5');arithmetic('sub',12,0xc002);compare_positive(12,0x1ffe)
    fail_if('ugt')
    wram_base(14)
    compare_positive(9,10);fail_if('ult','.Lngb_bit_reader_call_regular')
    compare_positive(7,132);fail_if('ule','.Lngb_bit_reader_call_regular')
    emit('ext 4\nld.w %r13, [%r8]')
    # The two callee bytes must not alias the two bytes written by CALL.
    for shift in (0,13):
        emit('ld.w %r11, %r13')
        if shift:emit(f'srl %r11, {shift}')
        mask(11,8191)
        emit('sub %r11, %r12\ncmp %r11, 1');fail_if('ule','.Lngb_bit_reader_call_regular')
    emit('ld.w %r11, %r13');mask(11,8191)
    emit('add %r11, %r14\nld.ub %r12, [%r11]\ncmp %r12, 1');fail_if('eq','.Lngb_bit_reader_call_regular')
    bit_reader_transform()
    # CALL's stack bytes are observable after the matching RET. All four
    # writes are independent WRAM accesses and fit before the next event.
    emit('ld.w %r12, %r5');arithmetic('sub',12,0xc002)
    emit('add %r12, %r14');store_return_address(3)
    emit('add %r8, 24');arithmetic('sub',7,132);arithmetic('sub',9,10);resume_after_budget()
    # A partial budget, refill or alias can still execute a normal CALL.
    # All three instruction bytes are in the same mapped ROM page.
    emit('.Lngb_bit_reader_call_regular:\n.if !GB_NATIVE_POST_MEMORY_EVENTS_ENABLED')
    compare_positive(7,24);fail_if('ule')
    emit('.endif');pc_value(6)
    emit('ld.w %r12, %r6\nsrl %r12, 12\nsll %r12, 2\next 4\nld.w %r11, [%r0]\nadd %r12, %r11\nld.w %r12, [%r12]\nld.w %r11, %r6')
    mask(11,4095)
    emit('add %r12, %r11\nadd %r12, 1\nld.ub %r11, [%r12]+\nld.ub %r13, [%r12]\nsll %r13, 8\nor %r13, %r11')
    emit('ld.w %r12, %r5');arithmetic('sub',12,0xc002)
    emit('add %r12, %r14\nadd %r6, 3\nld.b [%r12]+, %r6\nsrl %r6, 8\nld.b [%r12], %r6\nsub %r5, 2\nld.w %r6, %r13')
    finish(24,0)
    emit('.endif')
    emit('.endif')
    emit('.if GB_NATIVE_NIBBLE_READ_ENABLED')
    for reg in range(6):
        emit(f'.Lngb_nibble_read_{reg}:');get8(reg,14)
        if reg!=5:emit('jp .Lngb_nibble_read')
    emit('.Lngb_nibble_read:')
    compare_positive(9,5);fail_if('ult','.Lngb_op_7e')
    compare_positive(7,40);fail_if('ule','.Lngb_op_7e')
    emit('ld.w %r11, %r4');read_byte(1)
    # The low byte selects a bit in the tested register. The next byte
    # encodes which value of that bit reaches SWAP A; the last is AND's mask.
    emit('ext 4\nld.w %r13, [%r8]\nld.ub %r12, %r13\nand %r14, %r12\nsrl %r13, 8\nld.ub %r12, %r13')
    emit('cmp %r14, %r12\njrne .Lngb_nibble_read_mask\nld.w %r11, %r1\nsll %r1, 4\nsrl %r11, 4\nld.ub %r1, %r1\nor %r1, %r11\nsub %r7, 4\nsub %r9, 1')
    emit('.Lngb_nibble_read_mask:\nsrl %r13, 8\nand %r1, %r13');zero_flags(1,10)
    emit('ext 0\nor %r10, -32');advance_pc(9);arithmetic('add',8,72)
    arithmetic('sub',7,36);arithmetic('sub',9,4);resume_after_budget()
    emit('.endif')
    emit('.if GB_NATIVE_COUNTER_PAIR_ENABLED')
    for reg in range(6):
        emit(f'.Lngb_counter_pair_{reg}:')
        compare_positive(9,10);fail_if('ult','.Lngb_counter_pair_load')
        compare_positive(7,104);fail_if('ule','.Lngb_counter_pair_load')
        wram_base(14);emit('ext 4\nld.w %r13, [%r8]')
        emit('ld.w %r11, %r13');mask(11,8191)
        emit('add %r11, %r14\nld.ub %r12, [%r11]')
        emit('ld.w %r11, %r13\nsrl %r11, 13');mask(11,8191)
        emit('add %r11, %r14\nld.ub %r14, [%r11]\nadd %r14, 1\nld.ub %r14, %r14\ncmp %r14, %r12')
        fail_if('eq','.Lngb_counter_pair_load')
        # The successful comparison supplies C to the second INC. Its other
        # flags come from the second result, using the ordinary INC table.
        emit('ld.b [%r11], %r14\nsub %r14, %r12\nsrl %r14, 4\nand %r14, 16\nand %r10, 15\nor %r10, %r14')
        emit('srl %r13, 26\nsub %r13, 32\nadd %r13, %r11\nld.ub %r1, [%r13]\nadd %r1, 1\nld.ub %r1, %r1\nld.b [%r13], %r1')
        address(11,'pgb_inc_flags')
        emit('add %r11, %r1\nld.ub %r11, [%r11]\nor %r10, %r11')
        put8(reg,12)
        advance_pc(21);arithmetic('add',8,168)
        arithmetic('sub',7,104);arithmetic('sub',9,10);resume_after_budget()
    emit('.Lngb_counter_pair_load:')
    event_guard(16,'.Lngb_counter_pair_load',enabled='GB_NATIVE_COUNTER_PAIR_ENABLED')
    emit('ext 4\nld.w %r11, [%r8]');mask(11,8191)
    wram_base(12);emit('add %r12, %r11\nld.ub %r1, [%r12]')
    finish(16,3)
    emit('.endif')
    def wram_call_guard(steps,cycles,fallback):
        compare_positive(9,steps);emit(f'jrult {fallback}')
        compare_positive(7,cycles);emit(f'jrle {fallback}')
        call_stack(-2,fallback)
        emit('ext 24\nld.w [%r0], %r12\next 4\nld.w %r13, [%r8]')

    def wram_call_return(steps,cycles,length=3):
        # CALL's two stack bytes remain visible after RET, even though SP
        # returns to its old value. The guards proved both writes independent.
        emit('ext 24\nld.w %r12, [%r0]');store_return_address(length)
        emit(f'add %r8, {length*8}')
        arithmetic('sub',7,cycles);arithmetic('sub',9,steps);resume_after_budget()

    def bit_reader_pair_load(steps,cycles,fallback):
        wram_call_guard(steps,cycles,fallback)
        # The low byte is the rotating value and the high byte is its counter.
        # Exclude CALL's stack writes from both byte addresses before loading.
        wram_base(14)
        emit('add %r14, %r13\nsub %r12, %r14\nadd %r12, 1\ncmp %r12, 2')
        emit(f'jrule {fallback}\nld.uh %r11, [%r14]\nld.w %r13, %r11\nsrl %r13, 8')

    def bit_reader_pair_store(rotation):
        emit(f'ld.ub %r1, %r11\nld.w %r12, %r1\nsrl %r12, {8-rotation}\nsll %r1, {rotation}\n'
             'ld.ub %r1, %r1\nor %r1, %r12\nsub %r13, 1\nsll %r13, 8\n'
             'or %r13, %r1\nld.h [%r14], %r13')

    def bit_reader_pair_flags(bit):
        mask(1,1<<bit);zero_flags(1,10);constant(11,32);emit('or %r10, %r11')

    emit('.if GB_NATIVE_WRAM_CALLS_ENABLED')
    emit('.if GB_NATIVE_BIT_READER_PAIR_ENABLED')
    for bit in range(8):
        fallback=label()
        emit(f'.Lngb_bit_reader_pair_{bit}:')
        bit_reader_pair_load(10,132,fallback)
        emit(f'cmp %r13, 1\njreq {fallback}')
        bit_reader_pair_store(1)
        bit_reader_pair_flags(bit)
        wram_call_return(10,132)
        emit(f'{fallback}:\njp .Lngb_wram_call_fallback')
    emit('.if GB_NATIVE_BIT_READER_TWICE_ENABLED')
    for reg in range(6):
        for bit in range(8):
            fallback=label()
            emit(f'.Lngb_bit_reader_twice_{reg}_{bit}:')
            bit_reader_pair_load(21,268,fallback)
            # Either call can take the refill branch. A zero counter wraps.
            emit(f'sub %r13, 1\ncmp %r13, 1\njrule {fallback}')
            bit_reader_pair_store(2)
            # Preserve the first rotation's selected bit in the copy register.
            mask(11,1<<((bit+7)%8))
            emit('sll %r11, 1' if bit else 'srl %r11, 7')
            put8(reg)
            bit_reader_pair_flags(bit)
            # The second CALL overwrites the first return address on this stack.
            wram_call_return(21,268,7)
            emit(f'{fallback}:\njp .Lngb_bit_reader_pair_{bit}')
    emit('.endif')
    emit('.endif')

    for reg in range(6):
        fallback=label()
        emit(f'.Lngb_counter_call_{reg}:')
        wram_call_guard(12,148,fallback)
        # R14 is the WRAM page of all three byte operands. Check the stack
        # pair against that page, including an overlap across its first byte.
        emit('ld.w %r14, %r13\nsrl %r14, 24\nsll %r14, 8')
        wram_base(11)
        emit('add %r14, %r11\nld.w %r11, %r12\nsub %r11, %r14\nadd %r11, 1')
        compare_positive(11,256);emit(f'jrule {fallback}')
        emit('ld.ub %r11, %r13\nadd %r11, %r14\nld.ub %r12, [%r11]')
        emit('srl %r13, 8\nld.ub %r11, %r13\nadd %r11, %r14\next 68\nld.w [%r0], %r11')
        emit(f'ld.ub %r11, [%r11]\nadd %r11, 1\nld.ub %r11, %r11\ncmp %r11, %r12\njreq {fallback}')
        emit(f'srl %r13, 8\nld.ub %r13, %r13\nadd %r13, %r14\nld.ub %r14, [%r13]\nadd %r14, 1\nld.ub %r14, %r14\ncmp %r14, 0\njreq {fallback}')
        emit('ext 68\nld.w %r1, [%r0]\nld.b [%r1], %r11\nld.b [%r13], %r14')
        emit('sub %r11, %r12\nsrl %r11, 4\nand %r11, 16\nand %r10, 15\nor %r10, %r11\nld.w %r1, %r14')
        address(11,'pgb_inc_flags');emit('add %r11, %r1\nld.ub %r11, [%r11]\nor %r10, %r11')
        put8(reg,12);wram_call_return(12,148)
        emit(f'{fallback}:\njp .Lngb_wram_call_fallback')

    for reg in range(6):
        fallback=label();unchanged=label()
        emit(f'.Lngb_wram_or_call_{reg}:')
        wram_call_guard(9,100,fallback)
        wram_base(11);emit('add %r13, %r11')
        emit(f'ld.w %r11, %r12\nsub %r11, %r13\nadd %r11, 1\ncmp %r11, 2\njrule {fallback}')
        emit('ld.uh %r13, [%r13]\nld.w %r14, %r13')
        arithmetic('sub',14,0xa000);compare_positive(14,0x1fff);emit(f'jrugt {fallback}')
        emit(f'ext 4\nld.w %r12, [%r0]\next 40\nld.w %r12, [%r12]\ncmp %r12, 0\njreq {fallback}')
        emit('add %r12, %r14\nld.ub %r14, [%r12]\nld.w %r4, %r13\nld.w %r1, %r14')
        get8(reg)
        emit(f'or %r1, %r11\ncmp %r1, %r14\njreq {unchanged}\nld.b [%r12], %r1')
        address(12,'ram_dirty');emit(f'ld.w %r11, 1\nld.w [%r12], %r11\n{unchanged}:')
        zero_flags(1,10);wram_call_return(9,100)
        emit(f'{fallback}:\njp .Lngb_wram_call_fallback')
    emit('.if GB_NATIVE_SHIFT_OR_CALL_ENABLED\n.Lngb_shift_or_call:')
    fallback,left,swap,narrow,shifted,unchanged=(label() for _ in range(6))
    wram_call_guard(19,184,fallback)
    wram_base(14)
    # Neither the mode byte nor either pointer byte can be a return address.
    emit('ld.w %r11, %r13');mask(11,8191)
    emit('add %r11, %r14\nsub %r12, %r11\nadd %r12, 1\ncmp %r12, 1')
    emit(f'jrule {fallback}\nld.ub %r11, [%r11]\nsrl %r13, 13\nadd %r13, %r14')
    emit('ext 24\nld.w %r12, [%r0]\nsub %r12, %r13\nadd %r12, 1\ncmp %r12, 2')
    emit(f'jrule {fallback}\nld.uh %r13, [%r13]\nld.w %r14, %r13')
    arithmetic('sub',14,0xa000);compare_positive(14,0x1fff);emit(f'jrugt {fallback}')
    emit(f'ext 4\nld.w %r12, [%r0]\next 40\nld.w %r12, [%r12]\ncmp %r12, 0\njreq {fallback}\nadd %r12, %r14')
    emit(f'cmp %r11, 0\njreq {shifted}\ncmp %r11, 1\njreq {left}\ncmp %r11, 2\njreq {swap}')
    # Charge the taken mode's extra cycles and steps over the unshifted path.
    emit(f'ld.w %r11, %r1\nsll %r11, 6\nsrl %r1, 2\nor %r1, %r11\nsub %r7, 48\nsub %r9, 6\njp {narrow}')
    emit(f'{left}:\nsll %r1, 2\nsub %r7, 44\nsub %r9, 5\njp {narrow}')
    emit(f'{swap}:\nld.w %r11, %r1\nsll %r11, 4\nsrl %r1, 4\nor %r1, %r11\nsub %r7, 32\nsub %r9, 4')
    emit(f'{narrow}:');mask(1,255)
    emit(f'{shifted}:\nld.w %r4, %r13');put8(3,1)
    emit(f'ld.ub %r14, [%r12]\nor %r1, %r14\ncmp %r1, %r14\njreq {unchanged}\nld.b [%r12], %r1')
    address(12,'ram_dirty');emit(f'ld.w %r11, 1\nld.w [%r12], %r11\n{unchanged}:')
    zero_flags(1,10);wram_call_return(13,136)
    emit(f'{fallback}:\njp .Lngb_wram_call_fallback\n.endif')
    emit('.if GB_NATIVE_NIBBLE_TABLE_CALL_ENABLED\n.Lngb_nibble_table_call:')
    fallback,normal_mode,test_bit,first,selected,nibble=(label() for _ in range(6))
    wram_call_guard(29,252,fallback)
    # All modes and pointers live on one WRAM page. Exclude stack writes
    # to that page before choosing the aliased ROM table.
    wram_base(11)
    emit('ld.w %r14, %r13\nsrl %r14, 24\nsll %r14, 8\nadd %r14, %r11\nsub %r12, %r14\nadd %r12, 1')
    compare_positive(12,256)
    emit(f'jrule {fallback}\nld.ub %r11, %r13\nadd %r11, %r14\nld.ub %r11, [%r11]\ncmp %r11, 0\njreq {normal_mode}')
    # R11 records the mode, pointer arm and low-byte carry for exact timing.
    emit(f'ld.w %r11, 1\nld.w %r12, 8\njp {test_bit}\n{normal_mode}:\nld.w %r12, 1\n{test_bit}:')
    emit(f'and %r12, %r3\njreq {first}\nsrl %r13, 16\nadd %r11, 2\njp {selected}\n{first}:\nsrl %r13, 8')
    emit(f'{selected}:\nld.ub %r13, %r13\nadd %r13, %r14\nld.uh %r13, [%r13]\nld.w %r14, %r1\nsrl %r14, 1')
    emit('ld.ub %r12, %r13\nadd %r12, %r14\nsrl %r12, 8\nsll %r12, 2\nor %r11, %r12')
    emit('add %r13, %r14\nld.uh %r13, %r13\nld.w %r14, %r13\nsrl %r14, 12')
    emit(f'cmp %r14, 8\njruge {fallback}\nsll %r14, 2\next 4\nld.w %r12, [%r0]\nadd %r14, %r12')
    emit(f'ld.w %r12, [%r14]\ncmp %r12, 0\njreq {fallback}\nld.w %r14, %r13');mask(14,4095)
    emit('add %r12, %r14\nld.ub %r14, [%r12]\nld.w %r4, %r13\nld.w %r13, %r1\nand %r13, 1');put8(1,13)
    emit(f'cmp %r13, 0\njrne {nibble}\nsrl %r14, 4\n{nibble}:\nld.w %r1, %r14\nand %r1, 15');put8(3,1)
    # The alternate pointer arm saves eight cycles. Low-byte carry costs
    # one instruction, with the same total cycles on either carry arm.
    emit('ld.w %r14, %r11\nand %r14, 1\nld.w %r13, %r11\nsrl %r13, 1\nand %r13, 1\nsub %r14, %r13')
    emit('sub %r9, %r14\nsrl %r11, 2\nsub %r9, %r11\nsll %r14, 3\nsub %r7, %r14')
    zero_flags(1,10);constant(11,32);emit('or %r10, %r11')
    wram_call_return(27,244)
    emit(f'{fallback}:\njp .Lngb_wram_call_fallback\n.endif')
    emit('.Lngb_wram_call_fallback:\nld.w %r11, %r5')
    arithmetic('sub',11,0xc002);compare_positive(11,0x1ffe);fail_if('ugt')
    wram_base(14);emit('jp .Lngb_bit_reader_call_regular\n.endif')

    emit('.if GB_NATIVE_LOAD_WORD_ENABLED')
    for jump in range(2):
        steps=4+jump
        cycles=40+12*jump
        fallback='.Lngb_load_word_first' if jump else '.Lngb_ptr_fa'
        for pair in (2,3,4):
            for odd in range(2):
                emit(f'.Lngb_load_word_{jump}_{pair}_{odd}:')
                compare_positive(9,steps);fail_if('ult',fallback)
                compare_positive(7,cycles);fail_if('ule',fallback)
                if jump:
                    emit('ext 4\nld.w %r13, [%r8]\nld.w %r11, %r13');mask(11,8191)
                    emit('ext 4\nld.w %r12, [%r0]\next 48\nld.w %r12, [%r12]\nadd %r12, %r11')
                else:emit('ext 4\nld.w %r12, [%r8]')
                if odd:
                    emit(f'ld.ub %r{pair}, [%r12]+\nld.ub %r1, [%r12]\nld.w %r11, %r1\nsll %r11, 8\nor %r{pair}, %r11')
                else:
                    emit(f'ld.uh %r{pair}, [%r12]\nld.w %r1, %r{pair}\nsrl %r1, 8')
                if jump:
                    emit('srl %r13, 13');advance_pc('%r13');emit('sll %r13, 3\nadd %r8, %r13')
                else:
                    advance_pc(8);arithmetic('add',8,64)
                arithmetic('sub',7,cycles);arithmetic('sub',9,steps);resume_after_budget()
    emit('.Lngb_load_word_first:')
    event_guard(16,'.Lngb_load_word_first',enabled='GB_NATIVE_LOAD_WORD_ENABLED')
    emit('ext 4\nld.w %r11, [%r8]');mask(11,8191)
    emit('ext 4\nld.w %r12, [%r0]\next 48\nld.w %r12, [%r12]\nadd %r12, %r11\nld.ub %r1, [%r12]')
    finish(16,3)
    emit('.endif')
    emit('.if GB_NATIVE_RAM_OR_ENABLED')
    for reg in range(6):
        emit(f'.Lngb_ram_or_{reg}:')
        compare_positive(9,3);fail_if('ult','.Lngb_op_7e')
        compare_positive(7,20);fail_if('ule','.Lngb_op_7e')
        # Only a fully mapped SRAM bank or ordinary WRAM has a writable
        # mapping with the same address for both the load and store.
        emit('ld.w %r14, %r4\nsrl %r14, 12\ncmp %r14, 10');fail_if('ult','.Lngb_op_7e')
        emit('cmp %r14, 15');fail_if('uge','.Lngb_op_7e')
        emit('ld.w %r12, %r14\nsll %r12, 2\next 4\nld.w %r13, [%r0]\nadd %r12, %r13\nld.w %r12, [%r12]\ncmp %r12, 0')
        fail_if('eq','.Lngb_op_7e')
        emit('ld.w %r11, %r4');mask(11,4095)
        emit('add %r12, %r11\nld.ub %r13, [%r12]\nld.w %r1, %r13')
        get8(reg)
        done=label()
        emit(f'or %r1, %r11\ncmp %r1, %r13\njreq {done}\nld.b [%r12], %r1\ncmp %r14, 12\njruge {done}')
        address(12,'ram_dirty');emit(f'ld.w %r11, 1\nld.w [%r12], %r11\n{done}:')
        zero_flags(1,10)
        advance_pc(3);emit('add %r8, 24\nsub %r7, 20\nsub %r9, 3');resume_after_budget()
    emit('.endif')
    # A translated jump that stays on the decoded page can move PC and the
    # stream cursor by the same signed byte displacement.
    near_jumps=[(0x18,None),(0x20,'nz'),(0x28,'z'),(0x30,'nc'),(0x38,'c'),
                (0xc3,None),(0xc2,'nz'),(0xca,'z'),(0xd2,'nc'),(0xda,'c')]
    for op,condition in near_jumps:
        target=f'.Lngb_near_{op:02x}';emit(target+':')
        event_guard(cycle_counts[op],target,post=True,memory=True)
        if condition:
            taken=label()
            branch_if_guest(condition,taken)
            finish(8 if op<0x40 else 12,LENGTHS[op]);emit(taken+':')
        emit('ext 4\nld.w %r11, [%r8]\n.if !GB_NATIVE_CURSOR_PC_ENABLED\nadd %r6, %r11\nsll %r11, 3\n.endif\nadd %r8, %r11')
        constant(11,cycle_counts[op]);emit('jp .Lngb_finish')
    emit('.if GB_NATIVE_NEAR_CALL_ENABLED')
    near_calls=[(0xcd,None),(0xc4,'nz'),(0xcc,'z'),(0xd4,'nc'),(0xdc,'c')]
    for op,condition in near_calls:
        fallback=handlers[op]
        emit(f'.Lngb_near_call_{op:02x}:')
        emit('cmp %r7, 24');fail_if('ule',fallback)
        taken_condition(condition,12,3)
        hram=label();common=label();retire=label()
        call_stack(-2,hram)
        emit(f'{common}:')
        store_return_address(3)
        emit(f'jp {retire}\n{hram}:')
        hram_stack_pair(-2,fallback)
        emit(f'ext 1\nand %r13, %r12\njrne {common}')
        pc_value(11);emit('add %r11, 3\nld.h [%r12], %r11')
        emit(f'{retire}:\nsub %r5, 2\next 4\nld.w %r11, [%r8]\nsra %r11, 16\nadd %r8, %r11')
        constant(11,24);emit('jp .Lngb_finish')
    emit('.balign 4\n.globl gb9288_native_near_call_dispatch\ngb9288_native_near_call_dispatch:')
    for op,_ in near_calls:emit(f'.long .Lngb_near_call_{op:02x}')
    emit('.endif')
    emit('.if GB_NATIVE_SELF_WAIT_ENABLED\n.Lngb_self_wait:\ncmp %r7, 12')
    many=label();emit(f'jrgt {many}\nld.w %r11, 12\njp .Lngb_finish\n{many}:')
    # ceil(R7 / 12) instructions reach the same event as the last JR.
    emit('ld.w %r11, %r7\nadd %r11, 11');constant(12,0xaaaaaaab)
    emit('mltu.w %r11, %r12\nld.w %r11, %ahr\nsrl %r11, 3')
    within=label();emit(f'cmp %r11, %r9\njrule {within}\nld.w %r11, %r9\n{within}:')
    emit('sub %r9, %r11\nsll %r11, 2\nld.w %r12, %r11\nsll %r11, 1\nadd %r11, %r12\nsub %r7, %r11')
    pending=label();emit(f'jrgt {pending}\njp .Lngb_timer\n{pending}:')
    emit('cmp %r9, 0');resume_after_budget()
    emit('.balign 4\n.globl gb9288_native_self_wait_dispatch\ngb9288_native_self_wait_dispatch:\n.long .Lngb_self_wait\n.endif')
    emit('.if GB_NATIVE_REPEAT_LOOP_ENABLED\n.Lngb_repeat_loop:')
    # Checking a proof only pays when the slice can retire a whole loop.
    compare_positive(9,repeat_min_steps);fail_if('ult','.Lngb_near_18')
    ready=label();compare_positive(7,repeat_min_steps*4)
    emit(f'jrgt {ready}\njp .Lngb_near_18\n{ready}:')
    pc_value(6);save_cpu()
    emit('ext 8\nld.w %r11, [%r0]\nsub %r11, %r7\next 16\nld.w [%r0], %r11\n'
         'ext 32\nld.w [%r0], %r9\nld.w %r6, %r0\ncall gb9288_native_repeat_bridge\njp .Lngb_reload')
    for op,condition in near_jumps[1:5]:
        emit(f'.Lngb_repeat_loop_{op:02x}:')
        branch_if_guest(condition,'.Lngb_repeat_loop')
        emit(f'jp .Lngb_near_{op:02x}')
    emit('.endif')
    emit('.if GB_NATIVE_COUNTED_LOOPS_ENABLED')
    for suffix,pair,first,steps,clocks in [('page',4,0x2e,9,88),('banked',3,0xd5,14,152)]:
        fallback=handlers[first]
        emit(f'.Lngb_counted_precheck_{suffix}:\ncmp %r9, {steps}');fail_if('ult',fallback)
        compare_positive(7,clocks);fail_if('ule',fallback)
        # A batch can skip only an inactive slot. A nonempty first slot or
        # a non-WRAM page goes straight to the ordinary first instruction.
        emit(f'ld.w %r11, %r{pair}')
        arithmetic('sub',11,0xc000);compare_positive(11,0x3dff);fail_if('ugt',fallback)
        mask(11,0x1f00)
        emit('ext 4\nld.w %r13, [%r8]')
        if suffix=='banked':emit('srl %r13, 8')
        emit('ld.ub %r12, %r13\nadd %r11, %r12');wram_base(12)
        emit('add %r11, %r12\nld.ub %r11, [%r11]')
        if suffix=='page':emit('srl %r13, 8\nld.ub %r13, %r13\nand %r11, %r13')
        else:emit('cmp %r11, 0')
        fail_if('ne',fallback)
        emit('jp .Lngb_counted')
    emit('.balign 4\n.globl gb9288_native_counted_precheck_dispatch\n'
         'gb9288_native_counted_precheck_dispatch:\n.long .Lngb_counted_precheck_page,.Lngb_counted_precheck_banked\n.endif')
    for feature,loop in [('MEMORY_POLL','memory_poll'),('COUNTED_LOOPS','counted'),
                         ('DISPLAY_IO','display_io'),('MAP_BULK','map_bulk')]:
        emit(f'.if GB_NATIVE_{feature}_ENABLED\n.Lngb_{loop}:')
        pc_value(6);save_cpu()
        emit('ext 8\nld.w %r11, [%r0]\nsub %r11, %r7\next 16\nld.w [%r0], %r11\n'
             f'ext 32\nld.w [%r0], %r9\nld.w %r6, %r0\ncall gb9288_native_{loop}_bridge')
        if feature in ('MEMORY_POLL','COUNTED_LOOPS','MAP_BULK'):emit('cmp %r4, 0\njrne .Lngb_loop_slow_instruction')
        emit('jp .Lngb_reload')
        emit(f'.balign 4\n.globl gb9288_native_{loop}_dispatch\ngb9288_native_{loop}_dispatch:')
        emit(f'.long .Lngb_{loop}\n.endif')
    emit('.if GB_NATIVE_MEMORY_POLL_ENABLED || GB_NATIVE_COUNTED_LOOPS_ENABLED || GB_NATIVE_MAP_BULK_ENABLED\n.Lngb_loop_slow_instruction:')
    # A rejected batch still has its original decoded page and clock. Run its
    # first guarded native instruction without flushing deferred drawing.
    emit('ld.w %r13, %r4');load_cpu()
    emit('ext 48\nld.w %r8, [%r0]\nld.ub %r11, %r6\nsll %r11, 3\nadd %r8, %r11')
    cache_pc()
    emit('ext 8\nld.w %r7, [%r0]\next 16\nld.w %r11, [%r0]\nsub %r7, %r11\next 32\nld.w %r9, [%r0]\njp %r13\n.endif')
    emit('.if GB_NATIVE_DISPLAY_IO_ENABLED')
    for op in (0xe0,0xea):
        length=LENGTHS[op];clocks=4+4*length
        slow='.Lngb_display_io'
        emit(f'.Lngb_display_{op:02x}:')
        emit(f'cmp %r7, {clocks}');fail_if('ule',slow)
        emit('ext 84\nld.w %r11, [%r0]\ncmp %r7, %r11');fail_if('ule',slow)
        immediate()
        # This helper changes only display registers, before any pending draw.
        emit('pushn %r11\next 28\nld.w %r6, [%r0]\nld.w %r7, %r11\nld.w %r8, %r1\n'
             'call gb9288_native_display_byte\nld.w %r12, %r4\npopn %r11\ncmp %r12, 0')
        fail_if('eq',slow)
        finish(clocks,length)
    emit('.balign 4\n.globl gb9288_native_display_short_dispatch\n'
         'gb9288_native_display_short_dispatch:\n.long .Lngb_display_e0,.Lngb_display_ea\n.endif')
    emit('.if GB_NATIVE_VRAM_ENABLED\n.Lngb_vram_absolute:\ncmp %r7, 16');fail_if('ule',handlers[0xea])
    immediate16()
    emit('ld.w %r12, %r1\ncall .Lngb_vram_store\ncmp %r11, 0');fail_if('eq',handlers[0xea])
    finish(16,3)
    emit('.balign 4\n.globl gb9288_native_vram_absolute_dispatch\n'
         'gb9288_native_vram_absolute_dispatch:\n.long .Lngb_vram_absolute\n.endif')
    emit('.if GB_NATIVE_CONTROL_WRITES_ENABLED')
    for name,offset in [('lyc',69),('if',15),('ie',255)]:
        for op in (0xe0,0xea):
            length=LENGTHS[op];clocks=4+4*length;fallback=handlers[op]
            emit(f'.Lngb_control_{name}_{op:02x}:')
            if name=='lyc':
                ready=label()
                emit(f'cmp %r7, 0\njrgt {ready}\njp {fallback}\n{ready}:')
                emit('ext 8\nld.w %r11, [%r0]\nsub %r11, %r7\next 16\nld.w [%r0], %r11\n'
                     'ext 32\nld.w [%r0], %r9\npushn %r10\nld.w %r6, %r0\nld.w %r7, %r1')
                constant(8,clocks)
                emit('call gb9288_native_lyc_write_bridge\nld.w %r11, %r4\npopn %r10\ncmp %r11, 2')
                fail_if('eq',fallback)
                emit('ext 8\nld.w %r7, [%r0]');advance_pc(length)
                emit(f'add %r8, {length*8}\nsub %r9, 1\ncmp %r11, 0\njreq .Lngb_fetch\njp .Lngb_exit')
            else:
                emit(f'cmp %r7, {clocks}');fail_if('ule',fallback)
                # The portable CPU handles any immediately unmasked IRQ.
                emit('ext 28\nld.w %r12, [%r0]\next 28\nld.ub %r11, [%r12]\nand %r11, 2')
                fail_if('ne',fallback)
                hram_base(12)
                if name=='if':
                    emit('ld.w %r11, %r1\next 3\nor %r11, -32')
                    emit(f'ext {offset}\nld.b [%r12], %r11')
                else:emit(f'ext {offset}\nld.b [%r12], %r1')
                finish(clocks,length)
    emit('.balign 4\n.globl gb9288_native_control_write_dispatch\ngb9288_native_control_write_dispatch:')
    for name in ('lyc','if','ie'):
        emit(f'.long .Lngb_control_{name}_e0,.Lngb_control_{name}_ea')
    emit('.endif')
    emit('.if GB_NATIVE_AUDIO_IO_ENABLED')
    audio_ops=(0xe0,0xea,0xf0,0xfa,0xe2,0xf2)
    for op in audio_ops:
        write=op<0xf0;dynamic=op in (0xe2,0xf2)
        fallback=handlers[op];length=LENGTHS[op];clocks=4+4*length
        emit(f'.Lngb_audio_{op:02x}:')
        emit(f'cmp %r7, {clocks}');fail_if('ule',fallback)
        if dynamic:
            emit('ld.ub %r11, %r2\nsub %r11, 16');compare_positive(11,47)
            fail_if('ugt',fallback);emit('add %r11, 16')
        else:immediate()
        if write:arithmetic('add',11,256)
        # The APU observes the current instruction time, but cannot change
        # the other guest registers or the native instruction deadline.
        emit('ext 8\nld.w %r12, [%r0]\nsub %r12, %r7\n'
             'ext 88\nld.w %r13, [%r0]\nadd %r12, %r13\n'
             'pushn %r12\next 28\nld.w %r6, [%r0]\nld.w %r7, %r11\n'
             'ld.w %r8, %r1\nld.w %r9, %r12\ncall gb9288_native_audio_value_bridge\n'
             'ld.w %r13, %r4\npopn %r12')
        compare_positive(13,255);fail_if('ugt',fallback)
        if not write:emit('ld.w %r1, %r13')
        finish(clocks,length)
    emit('.balign 4\n.globl gb9288_native_audio_io_dispatch\ngb9288_native_audio_io_dispatch:')
    for op in audio_ops:emit(f'.long .Lngb_audio_{op:02x}')
    emit('.endif')
    def finish_stack_rows(pairs):
        size=pairs*2
        emit(f'add %r5, {size}\nld.ub %r11, %r4\nadd %r11, {size}\nld.ub %r11, %r11')
        mask(4,0xff00)
        emit('or %r4, %r11')
        address(12,'pgb_inc_flags')
        emit('add %r12, %r11\nld.ub %r12, [%r12]\nand %r10, 31\nor %r10, %r12')
        advance_pc(pairs*5)
        arithmetic('add',8,pairs*40);arithmetic('sub',7,pairs*36)
        emit(f'sub %r9, {pairs*5}');resume_after_budget()
    emit('.if GB_NATIVE_STACK_ROW_PAIRS_ENABLED\n.Lngb_stack_row_pairs:')
    emit('cmp %r9, 10\njrult .Lngb_stack_row_pairs_fallback')
    compare_positive(7,72)
    emit('jrle .Lngb_stack_row_pairs_fallback')
    # Both groups must finish before an event or a deferred scanline can
    # observe the last store. Four aligned bytes stay on one tile map row.
    draw_barrier('.Lngb_stack_row_pairs_fallback',preceding_cycles=60)
    emit('ld.w %r14, %r4')
    arithmetic('sub',14,0x9800);compare_positive(14,0x7fc)
    emit('jrugt .Lngb_stack_row_pairs_fallback\nld.w %r11, %r14\nand %r11, 3\njrne .Lngb_stack_row_pairs_fallback')
    emit('ld.w %r11, %r5')
    arithmetic('sub',11,0xc000);compare_positive(11,0x1ffc)
    emit('jrugt .Lngb_stack_row_pairs_fallback')
    wram_base(12)
    emit('add %r12, %r11\next 64\nld.w %r13, [%r0]\nadd %r13, %r14')
    arithmetic('add',13,0x1800)
    emit('ld.w %r11, %r12\nor %r11, %r13\nand %r11, 3\njrne .Lngb_stack_row_pairs_fallback')
    emit('ld.w %r12, [%r12]\nld.w %r11, [%r13]\ncmp %r12, %r11\njreq .Lngb_stack_row_pairs_commit')
    emit('srl %r14, 5\nsll %r14, 2')
    address(11,'map_epoch')
    emit('add %r14, %r11\nld.w %r11, [%r14]\ncmp %r11, -2\njruge .Lngb_stack_row_pairs_fallback')
    emit('add %r11, 1\nld.w [%r14], %r11\nld.w [%r13], %r12\n.Lngb_stack_row_pairs_commit:')
    emit('ld.w %r3, %r12\nsrl %r3, 16')
    finish_stack_rows(2)
    emit('.Lngb_stack_row_pairs_fallback:\njp .Lngb_stack_rows\n.endif')
    emit('.if GB_NATIVE_STACK_ROWS_ENABLED\n.Lngb_stack_rows:')
    emit('cmp %r9, 5\njrult .Lngb_stack_rows_fallback')
    constant(11,36)
    emit('cmp %r7, %r11\njrule .Lngb_stack_rows_fallback')
    # The two stores must be aligned, inside the tile maps and on one map
    # row. The WRAM POP must also be an aligned, side-effect-free read.
    draw_barrier('.Lngb_stack_rows_fallback',preceding_cycles=24)
    emit('ld.w %r14, %r4')
    arithmetic('sub',14,0x9800)
    constant(12,0x7fe)
    emit('cmp %r14, %r12\njrugt .Lngb_stack_rows_fallback\nld.w %r11, %r14\nand %r11, 1\njrne .Lngb_stack_rows_fallback')
    stack_pair(0,'.Lngb_stack_rows_fallback')
    emit('ld.w %r11, %r12\nand %r11, 1\njrne .Lngb_stack_rows_fallback')
    emit('ld.uh %r13, [%r12]\next 64\nld.w %r12, [%r0]\nadd %r12, %r14')
    arithmetic('add',12,0x1800)
    emit('ld.uh %r11, [%r12]\ncmp %r13, %r11\njreq .Lngb_stack_rows_commit')
    emit('srl %r14, 5\nsll %r14, 2')
    address(11,'map_epoch')
    emit('add %r14, %r11\nld.w %r11, [%r14]\ncmp %r11, -1\njreq .Lngb_stack_rows_fallback')
    emit('add %r11, 1\nld.w [%r14], %r11\nld.h [%r12], %r13\n.Lngb_stack_rows_commit:')
    emit('ld.w %r3, %r13')
    finish_stack_rows(1)
    emit('.Lngb_stack_rows_fallback:\njp .Lngb_op_d1\n.endif')

    def register_alu(op):
        if 0x80<=op<0xc0 and (op&7)!=6:
            return (op>>3)&7,op&7
        if op>=0xc6 and (op&7)==6:
            return (op-0xc6)//8,8
        return None
    def flag_effects(op):
        alu=register_alu(op)
        if alu:return (0x10 if alu[0] in (1,3) else 0,0xf0)
        if op<0x40 and (op&7) in (4,5) and op>>3!=6:return (0,0xe0)
        if op<0x40 and (op&15)==9:return (0,0x70)
        if (0x40<=op<0x80 and 6 not in (op&7,(op>>3)&7)) or op in (0,0xf9):return (0,0)
        if op<0x40 and ((op&15) in (1,3,11) or (op&7)==6 and op>>3!=6):return (0,0)
        # An unmodeled instruction may observe flags, or exit before writing them.
        return (0xf0,0)
    def dead_flag_members(prefix):
        # A fused group has no timing exit between pure register instructions.
        # Keep flags live before memory operations and any unmodeled instruction.
        needed=0xf0;dead=set()
        for member,op in reversed(list(enumerate(prefix))):
            reads,writes=flag_effects(op)
            if writes and not (writes&needed):dead.add(member)
            needed=(needed&~writes)|reads
        return dead
    def emit_flagless(op,prefix_bytes):
        alu=register_alu(op)
        if alu:
            group,src=alu
            if group!=7:
                if src==8:emit(f'ext {4+prefix_bytes*8}\nld.w %r11, [%r8]');mask(11,255)
                else:get8(src)
                if group in (0,1,2,3):
                    emit(f'{"add" if group in (0,1) else "sub"} %r1, %r11')
                    if group in (1,3):
                        emit('ld.w %r11, %r10\nsrl %r11, 4');mask(11,1)
                        emit(f'{"add" if group==1 else "sub"} %r1, %r11')
                    mask(1,255)
                else:emit(f'{["and","xor","or"][group-4]} %r1, %r11')
            if group in (4,5,6) or op in (0x97,0xbf):mask(10,240)
        elif (op&15)==9:
            emit(f'add %r4, %r{2+(op>>4)}');mask(4,65535)
        else:
            reg=op>>3
            get8(reg);emit(f'{"sub" if op&1 else "add"} %r11, 1');mask(11,255);put8(reg)
    profile=json.loads((ROOT/'tools/profiles/native-opcode-sequences.json').read_text())
    patterns=[]
    for name,limit in [('terminal_sequences',32),('long_sequences',32),('triples',192),('pairs',64),
                       ('additional_sequences',50)]:
        added=0
        for row in profile.get(name,[]):
            ops=row[:-1]
            prefix=ops[:-1] if ops[-1] in terminal_entries else ops
            if name=='terminal_sequences' and ops[-1] not in terminal_entries:continue
            if not all(op in handlers and op not in CONTROL and op not in [0x0b,0x1b,0x2b,0x22,0xcb] for op in prefix):continue
            if ops in patterns:continue
            patterns.append(ops);added+=1
            if added>=limit:break
    patterns=sorted(patterns,key=lambda p:(p[0],p[1],-len(p),p[2:]))
    emit('.globl gb9288_native_super_begin\ngb9288_native_super_begin:')
    for index,ops in enumerate(patterns):
        first_handler=pointer_handlers.get(ops[0],handlers[ops[0]])
        terminal=terminal_entries.get(ops[-1]);prefix=ops[:-1] if terminal else ops
        emit(f'.Lngb_super_{index}:\ncmp %r9, {len(ops)}');fail_if('ult',first_handler)
        cycles=sum(cycle_counts[op] for op in ops)
        compare_positive(7,cycles);fail_if('ule',first_handler)
        if all(op==0xf0 for op in ops):
            # The decoder admits this variant only for side-effect-free I/O
            # offsets. Earlier A values are overwritten by the last read.
            emit(f'ext {4+(len(ops)-1)*16}\nld.w %r11, [%r8]\nld.ub %r1, [%r11]')
        else:
            prefix_bytes=prefix_cycles=0
            dead=dead_flag_members(prefix)
            for member,op in enumerate(prefix):
                if member in dead:
                    emit_flagless(op,prefix_bytes)
                    prefix_bytes+=LENGTHS[op];prefix_cycles+=cycle_counts[op]
                    continue
                body=bodies[op];position=0;done=f'.Lsuper_{index}_done_{member}'
                while position<len(body):
                    line=body[position]
                    suffix=linear_pc(LENGTHS[op])+[f'add %r8, {LENGTHS[op]*8}',f'ld.w %r11, {cycle_counts[op]}','jp .Lngb_finish']
                    if body[position:position+len(suffix)]==suffix:
                        position+=len(suffix)
                        if position<len(body):emit('jp '+done)
                        continue
                    if line=='ext 4' and position+1<len(body) and body[position+1]=='ld.w %r11, [%r8]':line=f'ext {4+prefix_bytes*8}'
                    line=re.sub(r'\.Lngb_(\d+)',lambda m:f'.Lsuper_{index}_{member}_{m[1]}',line)
                    if line=='jp .Lngb_exit' and member:line=f'jp .Lsuper_{index}_exit_{member}'
                    assert line!='jp .Lngb_finish',(index,op,body[position-3:position+1])
                    if line=='call .Lngb_vram_store' and prefix_cycles:
                        # Only the display barrier needs the clock at this
                        # member. The group's accounting stays at its start.
                        emit('.if GB_NATIVE_DEFERRED_DRAW_ENABLED')
                        arithmetic('sub',7,prefix_cycles)
                        emit(line)
                        arithmetic('add',7,prefix_cycles)
                        emit('.else')
                        emit(line)
                        emit('.endif')
                    else:emit(line)
                    position+=1
                emit(done+':');prefix_bytes+=LENGTHS[op];prefix_cycles+=cycle_counts[op]
        advance_pc(sum(LENGTHS[op] for op in prefix));arithmetic('add',8,sum(LENGTHS[op]*8 for op in prefix))
        arithmetic('sub',7,sum(cycle_counts[op] for op in prefix));arithmetic('sub',9,len(prefix))
        if terminal:
            # The bound above covers the terminal control instruction. It
            # still resolves its usual stack fallback and branch timing.
            emit('jp '+terminal)
        else:resume_after_budget()
        if not all(op==0xf0 for op in ops):
            for member in range(1,len(prefix)):
                emit(f'.Lsuper_{index}_exit_{member}:');advance_pc(sum(LENGTHS[op] for op in ops[:member]))
                arithmetic('add',8,sum(LENGTHS[op]*8 for op in ops[:member]))
                arithmetic('sub',7,sum(cycle_counts[op] for op in ops[:member]));arithmetic('sub',9,member);emit('jp .Lngb_exit')
    emit('.globl gb9288_native_super_end\ngb9288_native_super_end:')
    # Stack-relative operands resolve directly to a host WRAM pointer for
    # one load/store or a run of adjacent reads. Guard the whole address
    # range before changing any of the guest registers.
    stack_registers=(0,1,2,3,4,5,7)
    stack_reads=[(r,) for r in stack_registers]+[(1,2),(3,2),(2,3),(1,2,3)]
    stack_writes=[(r,) for r in stack_registers]
    emit('.if GB_NATIVE_STACK_ACCESS_ENABLED')
    for write,stack_patterns in [(False,stack_reads),(True,stack_writes)]:
        for index,pattern in enumerate(stack_patterns):
            operations=len(pattern)*2
            cycles=len(pattern)*16+4
            emit(f'.Lngb_stack_access_{int(write)}_{index}:\ncmp %r9, {operations}')
            fail_if('ult','.Lngb_op_f8')
            compare_positive(7,cycles);fail_if('ule','.Lngb_op_f8')
            emit('ext 4\nld.b %r11, [%r8]\nld.w %r12, %r5\nadd %r12, %r11')
            constant(13,0xc000);emit('ld.w %r14, %r12\nsub %r14, %r13')
            compare_positive(14,0x2000-len(pattern));fail_if('ugt','.Lngb_op_f8')
            stack_offset_flags(12)
            emit('ld.w %r4, %r12')
            wram_base(12);emit('add %r12, %r14')
            if write:
                get8(pattern[0]);emit('ld.b [%r12], %r11')
            else:
                for i,reg in enumerate(pattern):
                    target=1 if reg==7 else 11
                    emit(f'ld.ub %r{target}, [%r12]'+('+' if i!=len(pattern)-1 else ''))
                    put8(reg,target)
                if len(pattern)>1:emit(f'add %r4, {len(pattern)-1}')
            advance_pc(operations+1);arithmetic('add',8,(operations+1)*8)
            arithmetic('sub',7,cycles);arithmetic('sub',9,operations);resume_after_budget()
    for write,stack_patterns,name in [(0,stack_reads,'read'),(1,stack_writes,'write')]:
        symbol=f'gb9288_native_stack_{name}_dispatch'
        emit(f'.balign 4\n.globl {symbol}\n{symbol}:')
        for index in range(len(stack_patterns)):emit(f'.long .Lngb_stack_access_{write}_{index}')
    for index,op in enumerate((0xf5,0xf8,0x21)):
        # PUSH AF followed by INC SP is a one-byte argument push. Keep the
        # flags byte written below the final SP, even when it aliases a local.
        count=2 if op==0xf5 else 4
        cycles=24 if op==0xf5 else 44
        bytes=2 if op==0xf5 else LENGTHS[op]+3
        fallback=f'.Lngb_op_{op:02x}'
        emit(f'.Lngb_push_byte_{index}:\ncmp %r9, {count}')
        fail_if('ult',fallback)
        compare_positive(7,cycles);fail_if('ule',fallback)
        stack_pair(-2,fallback)
        if op==0xf8:
            emit('ext 4\nld.b %r11, [%r8]\nld.w %r14, %r5\nadd %r14, %r11')
            constant(13,0xc000);emit('sub %r14, %r13')
            compare_positive(14,0x1fff);fail_if('ugt',fallback)
            # Form the original HL result before computing its carries.
            emit('ld.w %r4, %r13\nadd %r4, %r14')
            stack_offset_flags(4)
        elif op==0x21:
            emit('ext 4\nld.w %r4, [%r8]\nld.w %r14, %r4')
            mask(14,8191)
        if op!=0xf5:
            wram_base(13);emit('add %r14, %r13\nld.ub %r1, [%r14]')
        emit('ld.w %r11, %r10')
        mask(11,240)
        emit('ld.b [%r12]+, %r11\nld.b [%r12], %r1\nsub %r5, 1')
        advance_pc(bytes);arithmetic('add',8,bytes*8)
        arithmetic('sub',7,cycles);arithmetic('sub',9,count);resume_after_budget()
    emit('.balign 4\n.globl gb9288_native_push_byte_dispatch\ngb9288_native_push_byte_dispatch:')
    emit('.long .Lngb_push_byte_0, .Lngb_push_byte_1, .Lngb_push_byte_2')
    emit('.endif')
    emit('.if GB_NATIVE_INDEXED_RECORD_ENABLED')
    def indexed_record(pair,through_call):
        extra=2*through_call
        cycles=176+28*pair+24*through_call
        ops=16+4*pair+through_call
        suffix='call_' if through_call else ''
        fallback=f'.Lngb_indexed_record_call_fallback_{pair}' if through_call else '.Lngb_op_c5'
        def bail(condition):
            if through_call:emit(f'jr{condition} {fallback}')
            else:fail_if(condition,fallback)

        emit(f'.Lngb_indexed_record_{suffix}{pair}:\ncmp %r9, {ops}')
        bail('ult')
        compare_positive(7,cycles);bail('ule')
        # R12 points to the bottom of both wrapper pushes. At a CALL site
        # the caller's return slot also has to fit in the same WRAM range.
        emit('ld.w %r11, %r5');constant(14,0xc004+extra);emit('sub %r11, %r14')
        compare_positive(11,0x1ff8-pair);bail('ugt')
        wram_base(12);emit('add %r12, %r11\next 6\nld.ub %r13, [%r12]\nsll %r13, 2')
        mask(13,255)
        emit('ext 4\nld.w %r11, [%r8]')
        if through_call:emit('ld.uh %r11, %r11')
        emit('add %r11, %r13')
        constant(14,0xc000);emit('cmp %r11, %r14');bail('ult')
        emit(f'ld.w %r14, %r5\nsub %r14, {4+extra+pair}\ncmp %r11, %r14')
        bail('uge')
        # The checked record is below the stack frame and inside WRAM.
        # The final ADD HL,BC keeps the zero flag of the last SLA C.
        zero_flags(13,10)
        emit('ext 4\nld.w %r14, [%r8]\nxor %r14, %r13\nxor %r14, %r11\nsrl %r14, 7')
        mask(14,32);emit('or %r10, %r14\nld.w %r4, %r11')
        wram_base(14);mask(11,8191);emit('add %r14, %r11')
        pc_value(11)
        if through_call:
            emit('add %r11, 3\next 4\nld.b [%r12], %r11\nsrl %r11, 8\next 5\nld.b [%r12], %r11')
            emit('ext 4\nld.w %r11, [%r8]\nsrl %r11, 16')
        else:emit(f'add %r11, {9+2*pair}')
        emit('ld.b [%r12], %r11\nsrl %r11, 8')
        emit('ext 1\nld.b [%r12], %r11\next 2\nld.b [%r12], %r2')
        emit('ld.w %r13, %r2\nsrl %r13, 8\next 3\nld.b [%r12], %r13')
        emit('ext 7\nld.ub %r1, [%r12]')
        if pair:
            emit('ext 8\nld.ub %r3, [%r12]\nld.b [%r14]+, %r3\nadd %r4, 2')
        else:mask(3,255)
        emit('ld.b [%r14], %r1\nld.w %r13, %r1\nsll %r13, 8\nor %r3, %r13')
        if through_call:
            advance_pc(3);emit('add %r8, 24')
            arithmetic('sub',7,cycles);arithmetic('sub',9,ops);resume_after_budget()
            emit(f'{fallback}:\njp .Lngb_wram_call_fallback')
        else:
            emit('ext 4\nld.ub %r6, [%r12]\next 5\nld.ub %r11, [%r12]')
            emit('sll %r11, 8\nor %r6, %r11\nadd %r5, 2')
            arithmetic('sub',9,ops-1);finish(cycles,0)
    for pair in (0,1):indexed_record(pair,False)
    emit('.balign 4\n.globl gb9288_native_indexed_record_dispatch\ngb9288_native_indexed_record_dispatch:')
    emit('.long .Lngb_indexed_record_0, .Lngb_indexed_record_1')
    emit('.if GB_NATIVE_WRAM_CALLS_ENABLED')
    for pair in (0,1):indexed_record(pair,True)
    emit('.balign 4\n.globl gb9288_native_indexed_record_call_dispatch\ngb9288_native_indexed_record_call_dispatch:')
    emit('.long .Lngb_indexed_record_call_0, .Lngb_indexed_record_call_1\n.endif\n.endif')
    emit('.if GB_NATIVE_IME_CONTROL_ENABLED')
    for name,clocks in [('di',4),('ei',4),('reti',16)]:
        ready=label()
        emit(f'.Lngb_ime_{name}:\ncmp %r7, {clocks}\njrgt {ready}\njp .Lngb_exit\n{ready}:')
        if name!='di':
            hram_base(13)
            emit('ext 15\nld.ub %r11, [%r13]\next 255\nld.ub %r12, [%r13]\nand %r11, %r12')
            mask(11,31)
            fail_if('ne')
        if name=='reti':
            pop_value()
            emit('ld.w %r6, %r11')
        # The packed flag byte follows the seven guest callback pointers.
        emit('ext 28\nld.w %r12, [%r0]\next 28\nld.ub %r11, [%r12]')
        emit('and %r11, -3' if name=='di' else 'or %r11, 2')
        emit('ext 28\nld.b [%r12], %r11')
        finish(clocks,0 if name=='reti' else 1)
    emit('.balign 4\n.globl gb9288_native_ime_dispatch\ngb9288_native_ime_dispatch:')
    emit('.long .Lngb_ime_di, .Lngb_ime_ei, .Lngb_ime_reti\n.endif')
    emit('.if GB_NATIVE_STAT_WAIT_ENABLED\n.Lngb_stat_wait:')
    emit('cmp %r9, 3');fail_if('ult','.Lngb_op_f0')
    compare_positive(7,32);fail_if('ule','.Lngb_op_f0')
    virtual=label()
    emit(f'ext 96\nld.w %r11, [%r0]\ncmp %r11, 0\njrgt {virtual}')
    emit(f'jrlt .Lngb_stat_wait_stable\njp .Lngb_op_f0\n{virtual}:')
    # The request records the visible scanline clock at R7 == 0. Subtract
    # the outstanding cycles and reduce modulo 456 to project the STAT mode.
    emit('sub %r11, %r7\nld.w %r12, %r11\nsrl %r12, 3')
    constant(13,9199);emit('mltu.w %r12, %r13\nld.w %r12, %alr\nsrl %r12, 19')
    constant(13,456);emit('mltu.w %r12, %r13\nld.w %r12, %alr\nsub %r11, %r12')
    constant(12,252);emit('cmp %r11, %r12\njruge .Lngb_stat_wait_clear')
    emit('ld.w %r14, %r11\nsub %r12, %r11\nadd %r12, 31\nsrl %r12, 5\njp .Lngb_stat_wait_busy')
    emit('.Lngb_stat_wait_stable:');hram_base(12);emit('ext 65\nld.ub %r11, [%r12]')
    emit('ext 4\nld.w %r1, [%r8]\nsrl %r1, 8\nand %r1, %r11\njreq .Lngb_stat_wait_clear\nld.w %r14, -1\nld.w %r12, 8')
    emit('.Lngb_stat_wait_busy:\nld.w %r13, %r7\nsub %r13, 1\nsrl %r13, 5')
    emit('cmp %r12, %r13\njrule .Lngb_stat_wait_cycles\nld.w %r12, %r13\n.Lngb_stat_wait_cycles:')
    emit('ld.w %r13, %r12\nsll %r13, 1\nadd %r13, %r12\ncmp %r13, %r9')
    emit('jrule .Lngb_stat_wait_steps\nld.w %r13, 3\nld.w %r12, 1\n.Lngb_stat_wait_steps:')
    emit('sll %r12, 5\ncmp %r14, 0\njrlt .Lngb_stat_wait_advance')
    # The last read may have crossed from OAM scan to pixel transfer. Its
    # masked mode is still observable if execution stops at this branch.
    emit('add %r14, %r12\nsub %r14, 32\nld.w %r1, 2')
    compare_positive(14,80)
    emit('jrult .Lngb_stat_wait_advance\next 4\nld.w %r1, [%r8]\nsrl %r1, 8')
    emit('.Lngb_stat_wait_advance:\nsub %r7, %r12\nsub %r9, %r13')
    constant(10,32);resume_after_budget()
    emit('.Lngb_stat_wait_clear:\nld.w %r1, 0')
    constant(10,160);advance_pc(6);arithmetic('add',8,48)
    arithmetic('sub',7,28);arithmetic('sub',9,3);resume_after_budget()
    emit('.balign 4\n.globl gb9288_native_stat_wait_dispatch\ngb9288_native_stat_wait_dispatch:')
    emit('.long .Lngb_stat_wait\n.endif')
    emit('.if GB_NATIVE_LCD_READ_ENABLED')
    for stat in (0,1):
        ready=label();emit(f'.Lngb_lcd_read_{stat}:\ncmp %r7, 12\njrgt {ready}\njp .Lngb_op_f0\n{ready}:')
        projected=label()
        emit(f'ext 96\nld.w %r11, [%r0]\ncmp %r11, 0\njrgt {projected}\njp .Lngb_op_f0\n{projected}:')
        # Recover the current line from the pending visible clock, without
        # first publishing any scheduled pixels.
        emit('sub %r11, %r7');constant(13,0x8fb824)
        emit('mltu.w %r11, %r13\nld.w %r12, %ahr')
        hram_base(14);emit('ext 68\nld.ub %r13, [%r14]\nadd %r13, %r12')
        if stat:
            constant(14,456);emit('mltu.h %r12, %r14\nld.w %r14, %alr\nsub %r11, %r14')
            hram_base(14)
            emit('ext 65\nld.ub %r1, [%r14]');mask(1,252)
            # The core updates coincidence when LY advances or LYC is written.
            no_coincidence=label();emit(f'cmp %r12, 0\njreq {no_coincidence}')
            mask(1,248)
            emit(f'ext 69\nld.ub %r14, [%r14]\ncmp %r14, %r13\njrne {no_coincidence}\nor %r1, 4\n{no_coincidence}:')
            oam=label();done=label()
            compare_positive(11,80);emit(f'jrult {oam}')
            compare_positive(11,252);emit(f'jruge {done}\nor %r1, 3\njp {done}\n{oam}:\nor %r1, 2\n{done}:')
        else:emit('ld.w %r1, %r13')
        finish(12,2)
    emit('.Lngb_stat_bit_wait:')
    # LDH A,(STAT); BIT 1,A; JR NZ busy. Only consecutive taken branches
    # are batched. The last read still supplies A and the ordinary BIT flags.
    fallback='.Lngb_lcd_read_1'
    emit('cmp %r9, 6');fail_if('ult',fallback)
    ready=label();compare_positive(7,64)
    emit(f'jrgt {ready}\njp {fallback}\n{ready}:')
    projected=label()
    emit(f'ext 96\nld.w %r11, [%r0]\ncmp %r11, 0\njrgt {projected}\njp {fallback}\n{projected}:')
    emit('sub %r11, %r7');constant(13,0x8fb824)
    emit('mltu.w %r11, %r13\nld.w %r12, %ahr')
    constant(13,456);emit('mltu.h %r12, %r13\nld.w %r13, %alr\nsub %r11, %r13\nld.w %r14, %r11')
    constant(13,252);emit('cmp %r11, %r13');fail_if('uge',fallback)
    emit('sub %r13, %r11\nadd %r13, 31\nsrl %r13, 5\nld.w %r11, %r7\nsub %r11, 1\nsrl %r11, 5')
    capped=label();emit(f'cmp %r13, %r11\njrule {capped}\nld.w %r13, %r11\n{capped}:')
    emit('cmp %r13, 2');fail_if('ult',fallback)
    emit('ld.w %r11, %r13\nsll %r11, 1\nadd %r11, %r13\ncmp %r9, %r11');fail_if('ult',fallback)
    emit('sll %r13, 5\nsub %r7, %r13\nsub %r9, %r11\nadd %r14, %r13\nsub %r14, 32')
    hram_base(13);emit('ext 65\nld.ub %r1, [%r13]');mask(1,252)
    coincidence=label()
    emit(f'cmp %r12, 0\njreq {coincidence}')
    mask(1,248);emit('ext 68\nld.ub %r11, [%r13]\nadd %r12, %r11\next 69\nld.ub %r11, [%r13]\ncmp %r11, %r12')
    emit(f'jrne {coincidence}\nor %r1, 4\n{coincidence}:\nor %r1, 2')
    scan=label();compare_positive(14,80);emit(f'jrult {scan}\nor %r1, 1\n{scan}:')
    mask(10,31);emit('ext 0\nor %r10, -32');resume_after_budget()
    emit('.balign 4\n.globl gb9288_native_stat_bit_wait_dispatch\ngb9288_native_stat_bit_wait_dispatch:\n.long .Lngb_stat_bit_wait')
    emit('.balign 4\n.globl gb9288_native_lcd_read_dispatch\ngb9288_native_lcd_read_dispatch:\n.long .Lngb_lcd_read_0, .Lngb_lcd_read_1\n.endif')
    emit('.if GB_NATIVE_TABLE_SCAN_ENABLED')
    for reg in range(4):
        entry=f'.Lngb_table_scan_{reg}'
        fallback=f'.Lngb_table_scan_fallback_{reg}'
        emit(entry+':')
        # One complete nonmatching iteration uses six instructions and
        # 48 clocks. Both bytes must share a side-effect-free mapped page.
        emit(f'cmp %r9, 6\njrult {fallback}')
        compare_positive(7,48)
        emit(f'jrle {fallback}\nld.w %r11, %r4')
        mask(11,4095)
        compare_positive(11,4095)
        emit(f'jreq {fallback}\nld.w %r12, %r4\nsrl %r12, 12\nsll %r12, 2\next 4\nld.w %r13, [%r0]\nadd %r12, %r13\nld.w %r12, [%r12]\ncmp %r12, 0\njreq {fallback}')
        emit(f'add %r12, %r11\nld.ub %r13, [%r12]\next 4\nld.w %r11, [%r8]\ncmp %r13, %r11\njreq {fallback}')
        get8(reg)
        emit(f'cmp %r13, %r11\njreq {fallback}\nsll %r13, 8\nor %r13, %r11')
        address(14,'gb9288_native_alu_flags')
        emit('add %r14, %r13\nld.ub %r10, [%r14]')
        mask(10,240)
        emit('ext 1\nld.ub %r1, [%r12]\nadd %r4, 2')
        mask(4,65535)
        arithmetic('sub',7,48)
        emit(f'sub %r9, 6\njrne {entry}\njp .Lngb_exit\n{fallback}:')
        emit(f'.if GB_NATIVE_POST_MEMORY_EVENTS_ENABLED\njp {post_entries[handlers[0x2a]]}\n'
             f'.else\njp {handlers[0x2a]}\n.endif')
    emit('.endif')
    emit('.if GB_NATIVE_CB_ARITHMETIC_ENABLED\n.Lngb_nibble_compare:')
    # SWAP A; AND n; CP m. Only the comparison's flags survive.
    fallback=cb_handlers[0x37]
    compare_positive(9,3);fail_if('ult',fallback)
    compare_positive(7,24);fail_if('ule',fallback)
    emit('ld.w %r12, %r1\nsrl %r12, 4\nsll %r1, 4\nor %r1, %r12\next 4\nld.w %r13, [%r8]')
    emit('ld.ub %r11, %r13\nand %r1, %r11\nld.w %r11, %r13\nsrl %r11, 8\nld.ub %r11, %r11')
    emit('ld.w %r12, %r1\nsll %r12, 8\nor %r12, %r11');address(11,'gb9288_native_alu_flags')
    emit('add %r12, %r11\nld.ub %r10, [%r12]');mask(10,240)
    advance_pc(6);arithmetic('add',8,48);arithmetic('sub',7,24);arithmetic('sub',9,3)
    resume_after_budget()
    # SLA A twice; LD C,A; SLA A; ADD A,C; ADD A,B.
    emit('.Lngb_shift_add:')
    fallback=cb_handlers[0x27]
    compare_positive(9,6);fail_if('ult',fallback)
    compare_positive(7,36);fail_if('ule',fallback)
    emit('ld.w %r11, %r1\nsll %r11, 2\nld.ub %r11, %r11');mask(2,0xff00)
    emit('or %r2, %r11\nsll %r1, 3\nadd %r1, %r11\nld.ub %r1, %r1')
    emit('ld.w %r11, %r2\nsrl %r11, 8\nld.w %r13, %r1\nsll %r13, 8\nor %r13, %r11');address(12,'gb9288_native_alu_flags')
    emit('add %r13, %r12\nld.ub %r10, [%r13]\nsll %r10, 4');mask(10,240)
    emit('add %r1, %r11\nld.ub %r1, %r1');advance_pc(9);arithmetic('add',8,72);arithmetic('sub',7,36);arithmetic('sub',9,6)
    resume_after_budget();emit('.endif')
    emit('.if GB_NATIVE_STRIDE_FILL_ENABLED\n.Lngb_stride_fill:')
    def stride_fill_guard(fallback):
        emit(f'cmp %r9, 5\njrult {fallback}')
        compare_positive(7,40)
        emit(f'jrle {fallback}\nld.w %r11, %r4\nsrl %r11, 13\ncmp %r11, 6\njrne {fallback}')
        emit(f'ld.ub %r11, %r4\ncmp %r11, %r1\njreq {fallback}')
    # With no taken RET Z, the body writes plain WRAM and returns to the
    # same decoded opcode. The last 16-bit addition supplies H and C.
    stride_fill_guard('.Lngb_stride_fill_fallback')
    wram_base(14);arithmetic('sub',14,0xc000)
    emit('.Lngb_stride_fill_iteration:\nld.w %r11, %r4\nadd %r11, %r14\nld.w %r12, %r2\nsrl %r12, 8\nld.b [%r11], %r12')
    emit('ld.w %r13, %r4\nld.w %r12, %r4\nadd %r12, %r3\nld.uh %r4, %r12\nsub %r9, 5')
    arithmetic('sub',7,40);stride_fill_guard('.Lngb_stride_fill_done')
    emit('jp .Lngb_stride_fill_iteration\n.Lngb_stride_fill_done:')
    emit('xor %r13, %r3\nxor %r13, %r12\nsrl %r13, 7');mask(13,32)
    emit('srl %r12, 8\nsrl %r12, 4\nand %r12, 16\nand %r10, 15\nor %r10, %r13\nor %r10, %r12')
    emit('cmp %r9, 0\njreq .Lngb_exit\n.Lngb_stride_fill_fallback:\njp .Lngb_op_bd\n.endif')
    emit('.if GB_NATIVE_SHIFT_SUBTRACT_ENABLED\n.Lngb_shift_subtract:')
    division_fallback='.Lngb_shift_subtract_fallback'
    emit(f'cmp %r9, 19\njrult {division_fallback}')
    compare_positive(7,156)
    emit(f'jrle {division_fallback}')
    call_stack(-2,division_fallback)
    # R12 points to the two PUSH bytes. The saved counter must be independent.
    emit('ext 4\nld.w %r13, [%r8]\nld.w %r11, %r13\nsub %r11, %r12\ncmp %r11, 1')
    emit(f'jrule {division_fallback}\nld.b [%r13], %r1')
    # Four rotations shift BC:HL left by one bit and pass the top bit to SBC.
    emit('ld.w %r11, %r4\nsrl %r11, 15\nsll %r4, 1\nsrl %r10, 4\nand %r10, 1\nor %r4, %r10\nld.uh %r4, %r4')
    emit('ld.w %r14, %r2\nsrl %r14, 15\nsll %r2, 1\nor %r2, %r11\nld.uh %r2, %r2')
    emit('ld.b [%r12]+, %r2\nld.w %r11, %r2\nsrl %r11, 8\nld.b [%r12], %r11')
    emit('ld.w %r11, %r2\nsub %r11, %r3\nsub %r11, %r14\njrlt .Lngb_shift_subtract_borrow')
    # The successful subtraction discards the stack value. Otherwise POP
    # restores BC, which still holds the original shifted value here.
    emit('ld.uh %r2, %r11\nld.w %r10, 16');arithmetic('sub',7,152)
    emit('jp .Lngb_shift_subtract_count\n.Lngb_shift_subtract_borrow:\nld.w %r10, 0');arithmetic('sub',7,156)
    emit('.Lngb_shift_subtract_count:\nsub %r1, 1\nld.ub %r1, %r1')
    address(11,'pgb_dec_flags');emit('add %r11, %r1\nld.ub %r11, [%r11]\nor %r10, %r11')
    emit('cmp %r1, 0\njrne .Lngb_shift_subtract_commit\nadd %r7, 4')
    advance_pc(32);arithmetic('add',8,256)
    emit('.Lngb_shift_subtract_commit:\nsub %r9, 19');resume_after_budget()
    emit(f'{division_fallback}:\n.if GB_NATIVE_POST_MEMORY_EVENTS_ENABLED\njp {post_entries[pointer_handlers[0xea]]}\n.else\njp .Lngb_ptr_ea\n.endif\n.endif')
    emit('.if GB_NATIVE_STRIDED_TILE_COPY_ENABLED\n.Lngb_strided_tile:')
    # Retire one row while the 18 guest instructions fit before the next
    # event. The first two stack bytes and the destination must be WRAM.
    tile_fallback='.Lngb_strided_tile_fallback'
    emit(f'cmp %r9, 18\njrult {tile_fallback}')
    compare_positive(7,160)
    emit(f'jrle {tile_fallback}\nld.w %r11, %r4')
    arithmetic('sub',11,0xc000)
    compare_positive(11,0x1ffc)
    emit(f'jrugt {tile_fallback}\nld.w %r12, %r5')
    arithmetic('sub',12,0xc002)
    compare_positive(12,0x1ffe)
    emit(f'jrugt {tile_fallback}\nld.w %r13, %r11\nsub %r13, %r12\nadd %r13, 3\ncmp %r13, 4\njrule {tile_fallback}')
    wram_base(14)
    emit('add %r11, %r14\nadd %r12, %r14\nld.w %r14, %r3\nsrl %r14, 12\nsll %r14, 2')
    emit(f'ext 4\nld.w %r13, [%r0]\nadd %r14, %r13\nld.w %r14, [%r14]\ncmp %r14, 0\njreq {tile_fallback}\nld.w %r13, %r3')
    mask(13,4095)
    compare_positive(13,4092)
    emit(f'jrugt {tile_fallback}\nadd %r14, %r13')
    # Preserve the PUSH stores before reading any of the four source
    # bytes. Ordered byte copies also preserve forward WRAM overlap.
    emit('ld.b [%r12], %r2\nld.w %r13, %r2\nsrl %r13, 8\next 1\nld.b [%r12], %r13')
    for offset in range(4):
        emit('ld.ub %r1, [%r14]+')
        if offset:emit(f'ext {offset}')
        emit('ld.b [%r11], %r1')
    emit('add %r3, 4')
    mask(3,65535)
    emit('ext 4\nld.w %r11, [%r8]\nadd %r4, %r11\nld.w %r12, %r4\nsrl %r12, 12\nand %r12, 16')
    mask(4,65535)
    emit('ld.ub %r11, %r2\nsub %r11, 1')
    mask(11,255)
    mask(2,0xff00)
    emit('or %r2, %r11\nand %r10, 15\nor %r10, %r12')
    address(13,'pgb_dec_flags')
    emit('add %r13, %r11\nld.ub %r13, [%r13]\nor %r10, %r13')
    arithmetic('sub',7,160)
    emit('sub %r9, 18\ncmp %r11, 0\njreq .Lngb_strided_tile_done\ncmp %r9, 0\njreq .Lngb_exit\njp .Lngb_strided_tile')
    emit('.Lngb_strided_tile_done:\nadd %r7, 4');advance_pc(21)
    arithmetic('add',8,21*8)
    emit(f'jp .Lngb_fetch\n{tile_fallback}:')
    emit(f'.if GB_NATIVE_POST_MEMORY_EVENTS_ENABLED\njp {post_entries[handlers[0xc5]]}\n'
         f'.else\njp {handlers[0xc5]}\n.endif\n.endif')
    for stub,target,enabled in event_targets:
        if enabled:emit('.if '+enabled)
        emit(stub+':\n.if GB_NATIVE_EVENTS_ENABLED');address(12,target)
        emit('jp .Lngb_boundary\n.else\njp .Lngb_exit\n.endif')
        if enabled:emit('.endif')
    emit('.size gb9288_native_execute,.-gb9288_native_execute\n.section .rodata\n.balign 4\n.globl gb9288_native_dispatch\ngb9288_native_dispatch:')
    for op in range(256):emit('.long '+handlers.get(op,'.Lngb_exit'))
    emit('.globl gb9288_native_lazy_dispatch\ngb9288_native_lazy_dispatch:\n.long .Lngb_decode')
    emit('.globl gb9288_native_cb_dispatch\ngb9288_native_cb_dispatch:')
    for target in cb_handlers:emit('.long '+target)
    emit('.if GB_NATIVE_POST_STEP_EVENTS_ENABLED\n.globl gb9288_native_post_dispatch\ngb9288_native_post_dispatch:')
    for op in range(256):
        post_dispatch(handlers.get(op,'.Lngb_exit'))
    emit('.globl gb9288_native_post_cb_dispatch\ngb9288_native_post_cb_dispatch:')
    for target in cb_handlers:post_dispatch(target)
    emit('.endif')
    emit('.globl gb9288_native_delay16_dispatch\ngb9288_native_delay16_dispatch:')
    for target in delay16:emit('.long '+target)
    emit('.globl gb9288_native_delay8_dispatch\ngb9288_native_delay8_dispatch:')
    for target in delay8:emit('.long '+(target or '.Lngb_exit'))
    emit('.globl gb9288_native_pointer_dispatch\ngb9288_native_pointer_dispatch:')
    for op in pointer_ops:emit('.long '+pointer_handlers[op])
    emit('.if GB_NATIVE_POST_MEMORY_EVENTS_ENABLED\n.globl gb9288_native_post_pointer_dispatch\ngb9288_native_post_pointer_dispatch:')
    for op in pointer_ops:post_dispatch(pointer_handlers[op])
    emit('.endif')
    emit('.if GB_NATIVE_DEFERRED_DRAW_ENABLED\n.globl gb9288_native_scroll_dispatch\ngb9288_native_scroll_dispatch:')
    for op in (0xe0,0xea):post_dispatch(f'.Lngb_ptr_scroll_{op:02x}')
    emit('.endif')
    emit('.if GB_NATIVE_JOYPAD_ENABLED\n.globl gb9288_native_joypad_dispatch\ngb9288_native_joypad_dispatch:')
    for op in (0xe0,0xea):post_dispatch(f'.Lngb_joypad_{op:02x}')
    emit('.globl gb9288_native_joypad_read_dispatch\ngb9288_native_joypad_read_dispatch:')
    for reads in (6,10):
        for op in (0xe0,0xea):emit(f'.long .Lngb_joypad_{op:02x}_read_{reads}')
    emit('.endif')
    emit('.if GB_NATIVE_MBC3_BANK_ENABLED\n.globl gb9288_native_mbc3_bank_dispatch\ngb9288_native_mbc3_bank_dispatch:\n.long .Lngb_ptr_mbc3\n.globl gb9288_native_mbc3_wrapper_dispatch\ngb9288_native_mbc3_wrapper_dispatch:\n.long .Lngb_mbc3_wrapper_call,.Lngb_mbc3_wrapper_return\n.endif')
    emit('.if GB_NATIVE_MBC1_BANK_ENABLED\n.globl gb9288_native_mbc1_bank_dispatch\ngb9288_native_mbc1_bank_dispatch:\n.long .Lngb_ptr_mbc1\n.endif')
    emit('.if GB_NATIVE_MBC1_BANK_ENABLED && GB_NATIVE_MBC3_BANK_ENABLED\n.balign 4\n'
         '.globl gb9288_native_mapper_leaf_dispatch\ngb9288_native_mapper_leaf_dispatch:\n'
         '.long .Lngb_mapper_leaf_constant,.Lngb_mapper_leaf_mbc1,.Lngb_mapper_leaf_mbc3\n.endif')
    emit('.if GB_NATIVE_VRAM_COPY_LOOP_ENABLED\n.globl gb9288_native_vram_copy_dispatch\ngb9288_native_vram_copy_dispatch:\n.long .Lngb_vram_copy_loop\n.endif')
    emit('.if GB_NATIVE_BIT_READER_ENABLED\n.globl gb9288_native_bit_reader_dispatch\ngb9288_native_bit_reader_dispatch:\n.long .Lngb_bit_reader\n.endif')
    emit('.if GB_NATIVE_BIT_READER_CALL_ENABLED\n.globl gb9288_native_bit_reader_call_dispatch\ngb9288_native_bit_reader_call_dispatch:\n.long .Lngb_bit_reader_call\n.endif')
    emit('.if GB_NATIVE_NIBBLE_READ_ENABLED\n.globl gb9288_native_nibble_dispatch\ngb9288_native_nibble_dispatch:')
    for reg in range(6):emit(f'.long .Lngb_nibble_read_{reg}')
    emit('.endif')
    emit('.if GB_NATIVE_COUNTER_PAIR_ENABLED\n.globl gb9288_native_counter_pair_dispatch\ngb9288_native_counter_pair_dispatch:')
    for reg in range(6):emit(f'.long .Lngb_counter_pair_{reg}')
    emit('.endif')
    emit('.if GB_NATIVE_LOAD_WORD_ENABLED\n.globl gb9288_native_load_word_dispatch\ngb9288_native_load_word_dispatch:')
    for jump in range(2):
        for pair in (2,3,4):
            for odd in range(2):emit(f'.long .Lngb_load_word_{jump}_{pair}_{odd}')
    emit('.endif')
    emit('.if GB_NATIVE_RAM_OR_ENABLED\n.globl gb9288_native_ram_or_dispatch\ngb9288_native_ram_or_dispatch:')
    for reg in range(6):emit(f'.long .Lngb_ram_or_{reg}')
    emit('.endif')
    emit('.if GB_NATIVE_TABLE_SCAN_ENABLED\n.globl gb9288_native_table_scan_dispatch\n'
         'gb9288_native_table_scan_dispatch:')
    for reg in range(4):emit(f'.long .Lngb_table_scan_{reg}')
    emit('.endif')
    emit('.if GB_NATIVE_CB_ARITHMETIC_ENABLED\n.globl gb9288_native_nibble_compare_dispatch\n'
         'gb9288_native_nibble_compare_dispatch:\n.long .Lngb_nibble_compare\n'
         '.globl gb9288_native_shift_add_dispatch\ngb9288_native_shift_add_dispatch:\n.long .Lngb_shift_add\n.endif')
    emit('.if GB_NATIVE_STRIDE_FILL_ENABLED\n.globl gb9288_native_stride_fill_dispatch\n'
         'gb9288_native_stride_fill_dispatch:\n.long .Lngb_stride_fill\n.endif')
    emit('.if GB_NATIVE_SHIFT_SUBTRACT_ENABLED\n.globl gb9288_native_shift_subtract_dispatch\n'
         'gb9288_native_shift_subtract_dispatch:\n.long .Lngb_shift_subtract\n.endif')
    emit('.if GB_NATIVE_STRIDED_TILE_COPY_ENABLED\n.globl gb9288_native_strided_tile_dispatch\n'
         'gb9288_native_strided_tile_dispatch:\n.long .Lngb_strided_tile\n.endif')
    emit('.if GB_NATIVE_WRAM_CALLS_ENABLED')
    emit('.if GB_NATIVE_BIT_READER_PAIR_ENABLED\n.globl gb9288_native_bit_reader_pair_dispatch\n'
         'gb9288_native_bit_reader_pair_dispatch:')
    for bit in range(8):emit(f'.long .Lngb_bit_reader_pair_{bit}')
    emit('.if GB_NATIVE_BIT_READER_TWICE_ENABLED\n.globl gb9288_native_bit_reader_twice_dispatch\n'
         'gb9288_native_bit_reader_twice_dispatch:')
    for reg in range(6):
        for bit in range(8):emit(f'.long .Lngb_bit_reader_twice_{reg}_{bit}')
    emit('.endif')
    emit('.endif')
    for kind in ('counter_call','wram_or_call'):
        emit(f'.globl gb9288_native_{kind}_dispatch\ngb9288_native_{kind}_dispatch:')
        for reg in range(6):emit(f'.long .Lngb_{kind}_{reg}')
    emit('.if GB_NATIVE_SHIFT_OR_CALL_ENABLED\n.globl gb9288_native_shift_or_call_dispatch\n'
         'gb9288_native_shift_or_call_dispatch:\n.long .Lngb_shift_or_call\n.endif')
    emit('.if GB_NATIVE_NIBBLE_TABLE_CALL_ENABLED\n.globl gb9288_native_nibble_table_call_dispatch\n'
         'gb9288_native_nibble_table_call_dispatch:\n.long .Lngb_nibble_table_call\n.endif')
    emit('.endif')
    emit('.globl gb9288_native_near_dispatch\ngb9288_native_near_dispatch:')
    for op,_ in near_jumps:post_dispatch(f'.Lngb_near_{op:02x}')
    emit('.if GB_NATIVE_REPEAT_LOOP_ENABLED\n.globl gb9288_native_repeat_dispatch\n'
         'gb9288_native_repeat_dispatch:\n.long .Lngb_repeat_loop')
    for op,_ in near_jumps[1:5]:emit(f'.long .Lngb_repeat_loop_{op:02x}')
    emit('.endif')
    emit('.if GB_NATIVE_STACK_ROWS_ENABLED\n.globl gb9288_native_stack_rows_dispatch\n'
         'gb9288_native_stack_rows_dispatch:\n.long .Lngb_stack_rows\n.endif')
    emit('.if GB_NATIVE_STACK_ROW_PAIRS_ENABLED\n.globl gb9288_native_stack_row_pairs_dispatch\n'
         'gb9288_native_stack_row_pairs_dispatch:\n.long .Lngb_stack_row_pairs\n.endif')
    emit('.if GB_NATIVE_WRAM_ADD_STORE_ENABLED\n.globl gb9288_native_wram_add_store_dispatch\n'
         'gb9288_native_wram_add_store_dispatch:\n.long .Lngb_wram_add_store\n.endif')
    emit('.if GB_NATIVE_IO_ADDS_COPY_ENABLED\n.globl gb9288_native_io_adds_copy_dispatch\n'
         'gb9288_native_io_adds_copy_dispatch:\n.long .Lngb_io_adds_copy\n.endif')
    emit('.if GB_NATIVE_IO_CHAINS_ENABLED\n.globl gb9288_native_io_dispatch\ngb9288_native_io_dispatch:')
    for n in range(33):emit('.long '+(f'.Lngb_io_chain_{n}' if n>=3 else '.Lngb_ptr_f0'))
    emit('.endif')
    emit('.globl gb9288_native_super_dispatch\ngb9288_native_super_dispatch:')
    for index in range(len(patterns)):emit(f'.long .Lngb_super_{index}')
    emit('.if GB_NATIVE_BLOCKS_ENABLED')
    emit('.globl gb9288_native_block_targets\ngb9288_native_block_targets:')
    emit('.if GB_NATIVE_TIGHT_DISPATCH_ENABLED\n.long .Lngb_after_budget\n.else\n.long .Lngb_fetch\n.endif')
    emit('.long .Lngb_exit, .Lngb_vram_store')
    emit('.globl gb9288_native_block_cursor\ngb9288_native_block_cursor:\next 56\nld.w [%r0], %r14\next 56\nld.w %r14, [%r0]')
    template_entries=[]
    dead_bodies={}
    for op in ordinary_bodies:
        alu=register_alu(op)
        if (alu and alu[1]!=6) or (op<0x40 and (op&7) in (4,5) and op>>3!=6) or (op<0x40 and (op&15)==9):
            start=len(out)
            emit_flagless(op,0)
            finish(cycle_counts[op],LENGTHS[op])
            dead_bodies[op]=out[start:]
            del out[start:]
    for op in range(516):
        if op>=512:
            pointer_op=pointer_ops[op-512]
            body,cycles,byte_count,operand_words=bodies[pointer_op],cycle_counts[pointer_op],LENGTHS[pointer_op],3
        elif op>=256:
            body,cycles=cb_bodies[op-256]
            byte_count,operand_words=2,0
        elif op in ordinary_bodies and op not in CONTROL and op not in (0x0b,0x1b,0x2b,0x22,0xcb):
            body,cycles,byte_count=ordinary_bodies[op],cycle_counts[op],LENGTHS[op]
            operand_words=2 if byte_count>1 else 0
        else:
            template_entries.append(['.zero 16'])
            continue
        code,entry=block_template(op,body,cycles,byte_count,operand_words)
        emit('\n'.join(code));template_entries.append(entry)
    emit('.balign 4\n.globl gb9288_native_block_templates\ngb9288_native_block_templates:')
    for entry in template_entries:emit('\n'.join(entry))
    emit('.globl gb9288_native_block_dead_templates\ngb9288_native_block_dead_templates:')
    dead_entries=[]
    dead_code={}
    for op in range(256):
        if op not in dead_bodies:
            dead_entries.append(['.zero 16'])
            continue
        size=LENGTHS[op]
        code,entry=block_template(516+op,dead_bodies[op],cycle_counts[op],size,2 if size>1 else 0)
        dead_entries.append(entry)
        dead_code[op]=code
    for entry in dead_entries:emit('\n'.join(entry))
    for op in dead_bodies:emit('\n'.join(dead_code[op]))
    emit('.globl gb9288_native_block_flags\ngb9288_native_block_flags:')
    for op in range(256):
        reads,writes=flag_effects(op)
        emit(f'.byte {reads>>4|writes}')
    emit('.endif')
    emit('.if GB_NATIVE_ALU_TABLE_ENABLED || GB_NATIVE_BLOCKS_ENABLED\n.balign 4\n.globl gb9288_native_alu_flags\ngb9288_native_alu_flags:')
    for a in range(256):
        for start in range(0,256,32):
            emit('.byte '+','.join(str(binary_alu_flags(a,b)) for b in range(start,start+32)))
    emit('.endif')
    # Most handlers need only R11..R13. A few stack/memory handlers use R14;
    # preserve the cursor boundary only for those handlers and each exit arm.
    rewritten=[];starts=[i for i,line in enumerate(out) if re.fullmatch(r'\.Lngb_(?:(?:op|ptr|cb)_[0-9a-f]+|ptr_mbc3|bit_reader|(?:super|delay16|delay8)_\d+):',line)]
    rewritten.extend(out[:starts[0]])
    for j,start in enumerate(starts):
        end=starts[j+1] if j+1<len(starts) else next(i for i in range(start,len(out)) if out[i].startswith('.size '))
        body=out[start:end];uses_r14=any(re.search(r'%r14\b',line) for line in body)
        for k,line in enumerate(body):
            if uses_r14 and line in ('jp .Lngb_finish','jp .Lngb_finish_branch','jp .Lngb_fetch'):
                rewritten.extend(['.if !GB_NATIVE_FAST_FETCH_ENABLED','ext 56','ld.w %r14, [%r0]','.endif'])
            rewritten.append(line)
            if uses_r14 and k==0:rewritten.extend(['.if !GB_NATIVE_FAST_FETCH_ENABLED','ext 56','ld.w [%r0], %r14','.endif'])
    rewritten.extend(out[end:]);out=rewritten
    # C33 executes the word after jp.d before transferring control. The
    # immediate must fit without EXT so the slot contains a complete load.
    scheduled=[]
    for line in out:
        if (line in ('jp .Lngb_finish','jp .Lngb_finish_branch') and len(scheduled)>=2 and
            re.fullmatch(r'ld\.w %r11, (4|8|12|16|20|24)',scheduled[-1]) and
            not scheduled[-2].startswith('ext ')):
            load=scheduled.pop()
            if line=='jp .Lngb_finish':
                cycles=int(load.rsplit(' ',1)[1])
                timer=label();exhausted=label()
                scheduled.extend(['.if GB_NATIVE_INLINE_FINISH_ENABLED',f'sub %r7, {cycles}',
                                  f'jrle.d {timer}','sub %r9, 1',f'jreq {exhausted}',
                                  'ld.w %r12, [%r8]','jp %r12',f'{timer}:','jp .Lngb_timer',
                                  f'{exhausted}:','jp .Lngb_exit','.else'])
            scheduled.extend(['.if GB_NATIVE_DELAY_SLOTS_ENABLED',line.replace('jp ','jp.d ',1),load,
                              '.else',load,line,'.endif'])
            if line=='jp .Lngb_finish':scheduled.append('.endif')
        else:scheduled.append(line)
    # IQB fetch slots start at 16-byte boundaries. Only align entry points
    # reached by a jump, so execution never crosses assembler padding.
    aligned=[]
    dispatch_entries={'.Lngb_finish:','.Lngb_finish_branch:','.Lngb_decode:',
                      '.Lngb_ptr_mbc3:','.Lngb_bit_reader:'}
    for line in scheduled:
        if line in dispatch_entries or re.fullmatch(r'\.Lngb_(?:op|ptr|cb|near)_[0-9a-f]+_post:|\.Lngb_super_\d+:',line):
            aligned.extend(['.if GB_NATIVE_ALIGNED_DISPATCH_ENABLED','.balign 16','.endif'])
        aligned.append(line)
    out=aligned
    assembly='\n'.join(out)+'\n'
    header='/* Generated by tools/generate_native_cpu.py. No ROM content. */\n'
    header+='#if defined(GB_ENABLE_NATIVE_STACK_CACHE) && defined(GB_ENABLE_FAST_FETCH)\n'
    header+='__asm__(".equ GB_NATIVE_STACK_CACHE_ENABLED,1\\n");\n#else\n__asm__(".equ GB_NATIVE_STACK_CACHE_ENABLED,0\\n");\n#endif\n'
    header+='extern unsigned gb9288_native_execute(void *);\n'
    header+='#if defined(GB_ENABLE_LCD_EVENT_BATCH) && defined(PEANUT_GB_BATCH_TIMING) && (!defined(ENABLE_LCD) || ENABLE_LCD)\n__asm__(".equ GB_NATIVE_LCD_EVENT_BATCH_ENABLED,1\\n");\n#else\n__asm__(".equ GB_NATIVE_LCD_EVENT_BATCH_ENABLED,0\\n");\n#endif\n'
    header+='#if defined(GB_ENABLE_TIMER_OVERFLOW_BATCH) && defined(PEANUT_GB_BATCH_TIMING)\n__asm__(".equ GB_NATIVE_TIMER_OVERFLOW_BATCH_ENABLED,1\\n");\n#else\n__asm__(".equ GB_NATIVE_TIMER_OVERFLOW_BATCH_ENABLED,0\\n");\n#endif\n'
    header+='#ifdef GB_ENABLE_FAST_FETCH\n__asm__(".equ GB_NATIVE_FAST_FETCH_ENABLED,1\\n");\n#else\n__asm__(".equ GB_NATIVE_FAST_FETCH_ENABLED,0\\n");\n#endif\n'
    header+='#if defined(GB_ENABLE_NATIVE_ALIGNED_DISPATCH) && defined(GB_ENABLE_FAST_FETCH)\n__asm__(".equ GB_NATIVE_ALIGNED_DISPATCH_ENABLED,1\\n");\n#else\n__asm__(".equ GB_NATIVE_ALIGNED_DISPATCH_ENABLED,0\\n");\n#endif\n'
    header+='#ifdef GB_ENABLE_WRAM_STACK\n__asm__(".equ GB_NATIVE_WRAM_STACK_ENABLED,1\\n");\n#else\n__asm__(".equ GB_NATIVE_WRAM_STACK_ENABLED,0\\n");\n#endif\n'
    header+='#if defined(GB_ENABLE_WRAM_STACK) && defined(GB_ENABLE_NATIVE_HRAM_STACK)\n__asm__(".equ GB_NATIVE_HRAM_STACK_ENABLED,1\\n");\n#else\n__asm__(".equ GB_NATIVE_HRAM_STACK_ENABLED,0\\n");\n#endif\n'
    header+='#if defined(GB_ENABLE_NATIVE_WRAM_READ) && defined(GB_ENABLE_WRAM_STACK)\n__asm__(".equ GB_NATIVE_FAST_WRAM_READ_ENABLED,1\\n");\n#else\n__asm__(".equ GB_NATIVE_FAST_WRAM_READ_ENABLED,0\\n");\n#endif\n'
    header+='#if defined(GB_ENABLE_FAST_WRAM_STORE) && defined(GB_ENABLE_WRAM_STACK)\n__asm__(".equ GB_NATIVE_FAST_WRAM_STORE_ENABLED,1\\n");\n#else\n__asm__(".equ GB_NATIVE_FAST_WRAM_STORE_ENABLED,0\\n");\n#endif\n'
    header+='#if defined(GB_ENABLE_NATIVE_CALL_STACK) && defined(GB_ENABLE_WRAM_STACK)\n__asm__(".equ GB_NATIVE_CALL_STACK_ENABLED,1\\n");\n#else\n__asm__(".equ GB_NATIVE_CALL_STACK_ENABLED,0\\n");\n#endif\n'
    header+='#if defined(GB_ENABLE_NATIVE_BIT_READER) && defined(GB_ENABLE_FAST_FETCH) && !defined(GB_DISABLE_FAST_MEMORY)\n'
    header+='#define GB_NATIVE_BIT_READER 1\nextern const uintptr_t gb9288_native_bit_reader_dispatch;\n__asm__(".equ GB_NATIVE_BIT_READER_ENABLED,1\\n");\n#else\n__asm__(".equ GB_NATIVE_BIT_READER_ENABLED,0\\n");\n#endif\n'
    header+='#if defined(GB_ENABLE_NATIVE_BIT_READER_CALL) && defined(GB_NATIVE_BIT_READER)\n'
    header+='#define GB_NATIVE_BIT_READER_CALL 1\nextern const uintptr_t gb9288_native_bit_reader_call_dispatch;\n'
    header+='__asm__(".equ GB_NATIVE_BIT_READER_CALL_ENABLED,1\\n");\n#else\n__asm__(".equ GB_NATIVE_BIT_READER_CALL_ENABLED,0\\n");\n#endif\n'
    header+='#ifdef GB_ENABLE_NATIVE_ALU_TABLE\n#define GB_NATIVE_ALU_TABLE 1\nextern const uint8_t gb9288_native_alu_flags[65536];\n'
    header+='__asm__(".equ GB_NATIVE_ALU_TABLE_ENABLED,1\\n");\n#else\n__asm__(".equ GB_NATIVE_ALU_TABLE_ENABLED,0\\n");\n#endif\n'
    header+=('#if defined(GB_ENABLE_NATIVE_TABLE_SCAN) && defined(GB_NATIVE_ALU_TABLE) && '
             'defined(GB_ENABLE_FAST_FETCH) && defined(GB_ENABLE_NATIVE_EVENTS) && !defined(GB_DISABLE_FAST_MEMORY)\n')
    header+='#define GB_NATIVE_TABLE_SCAN 1\nextern const uintptr_t gb9288_native_table_scan_dispatch[4];\n'
    header+='__asm__(".equ GB_NATIVE_TABLE_SCAN_ENABLED,1\\n");\n#else\n__asm__(".equ GB_NATIVE_TABLE_SCAN_ENABLED,0\\n");\n#endif\n'
    header+=('#if defined(GB_ENABLE_NATIVE_CB_ARITHMETIC) && defined(GB_ENABLE_NATIVE_PLAIN_DECODE) && defined(GB_ENABLE_FAST_FETCH) && '
             'defined(GB_ENABLE_NATIVE_ALU_TABLE) && defined(GB_ENABLE_NATIVE_EVENTS) && defined(GB_ENABLE_SHORT_EXTENSIONS)\n')
    header+='#define GB_NATIVE_CB_ARITHMETIC 1\nextern const uintptr_t gb9288_native_nibble_compare_dispatch,gb9288_native_shift_add_dispatch;\n'
    header+='__asm__(".equ GB_NATIVE_CB_ARITHMETIC_ENABLED,1\\n");\n#else\n__asm__(".equ GB_NATIVE_CB_ARITHMETIC_ENABLED,0\\n");\n#endif\n'
    header+=('#if defined(GB_ENABLE_NATIVE_STRIDE_FILL) && defined(GB_ENABLE_FAST_FETCH) && '
             'defined(GB_ENABLE_NATIVE_EVENTS) && defined(GB_ENABLE_SHORT_EXTENSIONS) && !defined(GB_DISABLE_FAST_MEMORY)\n')
    header+='#define GB_NATIVE_STRIDE_FILL 1\nextern const uintptr_t gb9288_native_stride_fill_dispatch;\n'
    header+='__asm__(".equ GB_NATIVE_STRIDE_FILL_ENABLED,1\\n");\n#else\n__asm__(".equ GB_NATIVE_STRIDE_FILL_ENABLED,0\\n");\n#endif\n'
    header+=('#if defined(GB_ENABLE_NATIVE_SHIFT_SUBTRACT) && defined(GB_ENABLE_FAST_FETCH) && '
             'defined(GB_ENABLE_NATIVE_EVENTS) && defined(GB_ENABLE_SHORT_EXTENSIONS) && !defined(GB_DISABLE_FAST_MEMORY)\n')
    header+='#define GB_NATIVE_SHIFT_SUBTRACT 1\nextern const uintptr_t gb9288_native_shift_subtract_dispatch;\n'
    header+='__asm__(".equ GB_NATIVE_SHIFT_SUBTRACT_ENABLED,1\\n");\n#else\n__asm__(".equ GB_NATIVE_SHIFT_SUBTRACT_ENABLED,0\\n");\n#endif\n'
    header+=('#if defined(GB_ENABLE_NATIVE_STRIDED_TILE_COPY) && defined(GB_ENABLE_FAST_FETCH) && '
             'defined(GB_ENABLE_NATIVE_EVENTS) && defined(GB_ENABLE_SHORT_EXTENSIONS) && !defined(GB_DISABLE_FAST_MEMORY)\n')
    header+='#define GB_NATIVE_STRIDED_TILE_COPY 1\nextern const uintptr_t gb9288_native_strided_tile_dispatch;\n'
    header+='__asm__(".equ GB_NATIVE_STRIDED_TILE_COPY_ENABLED,1\\n");\n#else\n__asm__(".equ GB_NATIVE_STRIDED_TILE_COPY_ENABLED,0\\n");\n#endif\n'
    header+='#if defined(GB_ENABLE_NATIVE_NIBBLE_READ) && defined(GB_ENABLE_FAST_FETCH) && defined(GB_ENABLE_SHORT_EXTENSIONS)\n'
    header+='#define GB_NATIVE_NIBBLE_READ 1\nextern const uintptr_t gb9288_native_nibble_dispatch[6];\n'
    header+='__asm__(".equ GB_NATIVE_NIBBLE_READ_ENABLED,1\\n");\n#else\n__asm__(".equ GB_NATIVE_NIBBLE_READ_ENABLED,0\\n");\n#endif\n'
    header+='#if defined(GB_ENABLE_NATIVE_COUNTER_PAIR) && defined(GB_ENABLE_FAST_FETCH) && defined(GB_ENABLE_SHORT_EXTENSIONS) && !defined(GB_DISABLE_FAST_MEMORY)\n'
    header+='#define GB_NATIVE_COUNTER_PAIR 1\nextern const uintptr_t gb9288_native_counter_pair_dispatch[6];\n'
    header+='__asm__(".equ GB_NATIVE_COUNTER_PAIR_ENABLED,1\\n");\n#else\n__asm__(".equ GB_NATIVE_COUNTER_PAIR_ENABLED,0\\n");\n#endif\n'
    header+='#if defined(GB_ENABLE_NATIVE_LOAD_WORD) && defined(GB_ENABLE_FAST_FETCH) && !defined(GB_DISABLE_FAST_MEMORY)\n'
    header+='#define GB_NATIVE_LOAD_WORD 1\nextern const uintptr_t gb9288_native_load_word_dispatch[12];\n'
    header+='__asm__(".equ GB_NATIVE_LOAD_WORD_ENABLED,1\\n");\n#else\n__asm__(".equ GB_NATIVE_LOAD_WORD_ENABLED,0\\n");\n#endif\n'
    header+='#if defined(GB_ENABLE_NATIVE_RAM_OR) && defined(GB_ENABLE_FAST_FETCH) && defined(GB_ENABLE_MAPPED_CART_RAM) && !defined(GB_DISABLE_FAST_MEMORY)\n'
    header+='#define GB_NATIVE_RAM_OR 1\nextern const uintptr_t gb9288_native_ram_or_dispatch[6];\n'
    header+='__asm__(".equ GB_NATIVE_RAM_OR_ENABLED,1\\n");\n#else\n__asm__(".equ GB_NATIVE_RAM_OR_ENABLED,0\\n");\n#endif\n'
    header+=('#if defined(GB_ENABLE_NATIVE_WRAM_CALLS) && defined(GB_NATIVE_COUNTER_PAIR) && '
             'defined(GB_NATIVE_BIT_READER_CALL) && defined(GB_NATIVE_RAM_OR) && '
             'defined(GB_ENABLE_WRAM_STACK)\n')
    header+='#define GB_NATIVE_WRAM_CALLS 1\nextern const uintptr_t gb9288_native_counter_call_dispatch[6],gb9288_native_wram_or_call_dispatch[6];\n'
    header+='__asm__(".equ GB_NATIVE_WRAM_CALLS_ENABLED,1\\n");\n#else\n__asm__(".equ GB_NATIVE_WRAM_CALLS_ENABLED,0\\n");\n#endif\n'
    header+=('#if defined(GB_ENABLE_NATIVE_BIT_READER_PAIR) && defined(GB_NATIVE_WRAM_CALLS) && '
              'defined(__BYTE_ORDER__) && __BYTE_ORDER__==__ORDER_LITTLE_ENDIAN__\n')
    header+='#define GB_NATIVE_BIT_READER_PAIR 1\nextern const uintptr_t gb9288_native_bit_reader_pair_dispatch[8];\n'
    header+='__asm__(".equ GB_NATIVE_BIT_READER_PAIR_ENABLED,1\\n");\n#else\n__asm__(".equ GB_NATIVE_BIT_READER_PAIR_ENABLED,0\\n");\n#endif\n'
    header+='#if defined(GB_ENABLE_NATIVE_BIT_READER_TWICE) && defined(GB_NATIVE_BIT_READER_PAIR)\n'
    header+='#define GB_NATIVE_BIT_READER_TWICE 1\nextern const uintptr_t gb9288_native_bit_reader_twice_dispatch[48];\n'
    header+='__asm__(".equ GB_NATIVE_BIT_READER_TWICE_ENABLED,1\\n");\n#else\n__asm__(".equ GB_NATIVE_BIT_READER_TWICE_ENABLED,0\\n");\n#endif\n'
    header+='#if defined(GB_ENABLE_NATIVE_SHIFT_OR_CALL) && defined(GB_NATIVE_WRAM_CALLS)\n'
    header+='#define GB_NATIVE_SHIFT_OR_CALL 1\nextern const uintptr_t gb9288_native_shift_or_call_dispatch;\n'
    header+='__asm__(".equ GB_NATIVE_SHIFT_OR_CALL_ENABLED,1\\n");\n#else\n__asm__(".equ GB_NATIVE_SHIFT_OR_CALL_ENABLED,0\\n");\n#endif\n'
    header+='#if defined(GB_ENABLE_NATIVE_NIBBLE_TABLE_CALL) && defined(GB_NATIVE_WRAM_CALLS)\n'
    header+='#define GB_NATIVE_NIBBLE_TABLE_CALL 1\nextern const uintptr_t gb9288_native_nibble_table_call_dispatch;\n'
    header+='__asm__(".equ GB_NATIVE_NIBBLE_TABLE_CALL_ENABLED,1\\n");\n#else\n__asm__(".equ GB_NATIVE_NIBBLE_TABLE_CALL_ENABLED,0\\n");\n#endif\n'
    header+=('#if defined(GB_ENABLE_NATIVE_DEFERRED_DRAW) && defined(GB_ENABLE_LY_POLL_LINES) && '
             'defined(GB_ENABLE_LCD_EVENT_BATCH) && (!defined(ENABLE_LCD) || ENABLE_LCD) && '
             'defined(PEANUT_GB_FAST_HALT) && !defined(PEANUT_GB_PERF_PHASES) && '
             'defined(GB_ENABLE_FAST_FETCH) && defined(GB_ENABLE_MAPPED_DECODE) && defined(GB_ENABLE_LAZY_DECODE) && '
             'defined(GB_ENABLE_NATIVE_EVENTS) && defined(GB_ENABLE_TIGHT_DISPATCH) && defined(GB_ENABLE_NATIVE_POST_STEP_EVENTS) && '
             '!defined(GB_DISABLE_FAST_MEMORY) && !defined(GB_DISABLE_FAST_LOOPS)\n')
    header+='#define GB_NATIVE_DEFERRED_DRAW 1\nextern const uintptr_t gb9288_native_scroll_dispatch[2];\n'
    header+='__asm__(".equ GB_NATIVE_DEFERRED_DRAW_ENABLED,1\\n");\n#else\n__asm__(".equ GB_NATIVE_DEFERRED_DRAW_ENABLED,0\\n");\n#endif\n'
    header+='#if defined(GB_ENABLE_NATIVE_AUDIO_IO) && defined(PEANUT_GB_RUNTIME_AUDIO) && defined(GB_NATIVE_DEFERRED_DRAW) && defined(GB_ENABLE_NATIVE_PLAIN_DECODE)\n'
    header+='#define GB_NATIVE_AUDIO_IO 1\nextern const uintptr_t gb9288_native_audio_io_dispatch[6];\n'
    header+='__asm__(".equ GB_NATIVE_AUDIO_IO_ENABLED,1\\n");\n#else\n__asm__(".equ GB_NATIVE_AUDIO_IO_ENABLED,0\\n");\n#endif\n'
    header+='#if defined(GB_ENABLE_NATIVE_DISPLAY_IO) && defined(GB_NATIVE_DEFERRED_DRAW) && defined(GB_ENABLE_NATIVE_PLAIN_DECODE)\n'
    header+='#define GB_NATIVE_DISPLAY_IO 1\nextern const uintptr_t gb9288_native_display_short_dispatch[2];\n'
    header+='__asm__(".equ GB_NATIVE_DISPLAY_IO_ENABLED,1\\n");\n#else\n__asm__(".equ GB_NATIVE_DISPLAY_IO_ENABLED,0\\n");\n#endif\n'
    header+='#if defined(GB_ENABLE_NATIVE_JOYPAD) && defined(GB_ENABLE_MAPPED_DECODE) && defined(GB_ENABLE_FAST_FETCH) && defined(GB_ENABLE_LAZY_DECODE) && !defined(GB_DISABLE_FAST_MEMORY)\n'
    header+='#define GB_NATIVE_JOYPAD 1\nextern const uintptr_t gb9288_native_joypad_dispatch[2],gb9288_native_joypad_read_dispatch[4];\n'
    header+='__asm__(".equ GB_NATIVE_JOYPAD_ENABLED,1\\n");\n#else\n__asm__(".equ GB_NATIVE_JOYPAD_ENABLED,0\\n");\n#endif\n'
    header+='#if defined(GB_ENABLE_MAPPED_CART_RAM) && !defined(GB_DISABLE_FAST_MEMORY)\n__asm__(".equ GB_NATIVE_CART_RAM_ENABLED,1\\n");\n#else\n__asm__(".equ GB_NATIVE_CART_RAM_ENABLED,0\\n");\n#endif\n'
    header+='#if defined(GB_ENABLE_NATIVE_STACK_ROWS) && defined(GB_ENABLE_FAST_FETCH) && defined(GB_ENABLE_NATIVE_VRAM) && defined(PEANUT_GB_PACKED_LCD)\n#define GB_NATIVE_STACK_ROWS 1\n__asm__(".equ GB_NATIVE_STACK_ROWS_ENABLED,1\\n");\n#else\n__asm__(".equ GB_NATIVE_STACK_ROWS_ENABLED,0\\n");\n#endif\n'
    header+=('#if defined(GB_ENABLE_NATIVE_STACK_ROW_PAIRS) && defined(GB_NATIVE_STACK_ROWS) && '
             'defined(__BYTE_ORDER__) && __BYTE_ORDER__==__ORDER_LITTLE_ENDIAN__\n')
    header+='#define GB_NATIVE_STACK_ROW_PAIRS 1\nextern const uintptr_t gb9288_native_stack_row_pairs_dispatch;\n__asm__(".equ GB_NATIVE_STACK_ROW_PAIRS_ENABLED,1\\n");\n#else\n__asm__(".equ GB_NATIVE_STACK_ROW_PAIRS_ENABLED,0\\n");\n#endif\n'
    header+=('#if defined(GB_ENABLE_NATIVE_WRAM_ADD_STORE) && defined(GB_NATIVE_ALU_TABLE) && '
             'defined(GB_ENABLE_FAST_FETCH) && !defined(GB_DISABLE_FAST_MEMORY)\n')
    header+='#define GB_NATIVE_WRAM_ADD_STORE 1\nextern const uintptr_t gb9288_native_wram_add_store_dispatch;\n__asm__(".equ GB_NATIVE_WRAM_ADD_STORE_ENABLED,1\\n");\n#else\n__asm__(".equ GB_NATIVE_WRAM_ADD_STORE_ENABLED,0\\n");\n#endif\n'
    header+=('#if defined(GB_ENABLE_NATIVE_IO_ADDS_COPY) && defined(GB_NATIVE_ALU_TABLE) && '
             'defined(GB_ENABLE_FAST_FETCH) && defined(GB_ENABLE_NATIVE_EVENTS) && defined(GB_ENABLE_SHORT_EXTENSIONS) && '
             '!defined(GB_DISABLE_FAST_MEMORY)\n')
    header+='#define GB_NATIVE_IO_ADDS_COPY 1\nextern const uintptr_t gb9288_native_io_adds_copy_dispatch;\n__asm__(".equ GB_NATIVE_IO_ADDS_COPY_ENABLED,1\\n");\n#else\n__asm__(".equ GB_NATIVE_IO_ADDS_COPY_ENABLED,0\\n");\n#endif\n'
    header+='#if defined(GB_ENABLE_TIGHT_DISPATCH) && defined(GB_ENABLE_FAST_FETCH) && defined(GB_ENABLE_NATIVE_EVENTS)\n__asm__(".equ GB_NATIVE_TIGHT_DISPATCH_ENABLED,1\\n");\n#else\n__asm__(".equ GB_NATIVE_TIGHT_DISPATCH_ENABLED,0\\n");\n#endif\n'
    header+='#ifdef GB_ENABLE_NATIVE_DELAY_SLOTS\n__asm__(".equ GB_NATIVE_DELAY_SLOTS_ENABLED,1\\n");\n#else\n__asm__(".equ GB_NATIVE_DELAY_SLOTS_ENABLED,0\\n");\n#endif\n'
    header+='#if defined(GB_ENABLE_NATIVE_INLINE_FINISH) && defined(GB_ENABLE_NATIVE_POST_STEP_EVENTS) && defined(GB_ENABLE_TIGHT_DISPATCH) && defined(GB_ENABLE_FAST_FETCH) && defined(GB_ENABLE_NATIVE_EVENTS)\n'
    header+='__asm__(".equ GB_NATIVE_INLINE_FINISH_ENABLED,1\\n");\n#else\n__asm__(".equ GB_NATIVE_INLINE_FINISH_ENABLED,0\\n");\n#endif\n'
    header+='#if defined(GB_ENABLE_NATIVE_POST_STEP_EVENTS) && defined(GB_ENABLE_TIGHT_DISPATCH) && defined(GB_ENABLE_FAST_FETCH) && defined(GB_ENABLE_NATIVE_EVENTS)\n'
    header+='__asm__(".equ GB_NATIVE_POST_STEP_EVENTS_ENABLED,1\\n");\n'
    header+='extern const uintptr_t gb9288_native_post_dispatch[256],gb9288_native_post_cb_dispatch[256];\n'
    header+='#define GB_NATIVE_OPCODE_DISPATCH gb9288_native_post_dispatch\n#define GB_NATIVE_CB_DISPATCH gb9288_native_post_cb_dispatch\n'
    header+='#else\n__asm__(".equ GB_NATIVE_POST_STEP_EVENTS_ENABLED,0\\n");\n'
    header+='#define GB_NATIVE_OPCODE_DISPATCH gb9288_native_dispatch\n#define GB_NATIVE_CB_DISPATCH gb9288_native_cb_dispatch\n#endif\n'
    header+='#if defined(GB_ENABLE_NATIVE_POST_MEMORY_EVENTS) && defined(GB_ENABLE_NATIVE_POST_STEP_EVENTS) && defined(GB_ENABLE_TIGHT_DISPATCH) && defined(GB_ENABLE_FAST_FETCH) && defined(GB_ENABLE_NATIVE_EVENTS)\n'
    header+='__asm__(".equ GB_NATIVE_POST_MEMORY_EVENTS_ENABLED,1\\n");\nextern const uintptr_t gb9288_native_post_pointer_dispatch[4];\n'
    header+='#define GB_NATIVE_POINTER_DISPATCH gb9288_native_post_pointer_dispatch\n#else\n__asm__(".equ GB_NATIVE_POST_MEMORY_EVENTS_ENABLED,0\\n");\n'
    header+='#define GB_NATIVE_POINTER_DISPATCH gb9288_native_pointer_dispatch\n#endif\n'
    header+='#if defined(GB_ENABLE_MAPPED_DECODE) && defined(GB_ENABLE_FAST_FETCH) && defined(GB_ENABLE_LAZY_DECODE)\n__asm__(".equ GB_NATIVE_MAPPED_DECODE_ENABLED,1\\n");\n#else\n__asm__(".equ GB_NATIVE_MAPPED_DECODE_ENABLED,0\\n");\n#endif\n'
    header+='#if defined(GB_ENABLE_NATIVE_FAST_BRANCH) && defined(GB_ENABLE_MAPPED_DECODE) && defined(GB_ENABLE_FAST_FETCH) && defined(GB_ENABLE_LAZY_DECODE) && defined(GB_ENABLE_TIGHT_DISPATCH) && defined(GB_ENABLE_NATIVE_EVENTS) && defined(GB_ENABLE_NATIVE_DELAY_SLOTS) && defined(GB_ENABLE_NATIVE_POST_STEP_EVENTS) && defined(GB_ENABLE_NATIVE_POST_MEMORY_EVENTS) && defined(GB_ENABLE_SHORT_EXTENSIONS)\n__asm__(".equ GB_NATIVE_FAST_BRANCH_ENABLED,1\\n");\n#else\n__asm__(".equ GB_NATIVE_FAST_BRANCH_ENABLED,0\\n");\n#endif\n'
    header+=('#if defined(GB_ENABLE_NATIVE_CURSOR_PC) && defined(GB_ENABLE_FAST_FETCH) && '
             'defined(GB_ENABLE_NATIVE_EVENTS)\n')
    header+='#define GB_NATIVE_CURSOR_PC 1\n__asm__(".equ GB_NATIVE_CURSOR_PC_ENABLED,1\\n");\n#else\n__asm__(".equ GB_NATIVE_CURSOR_PC_ENABLED,0\\n");\n#endif\n'
    header+='#if defined(GB_ENABLE_NATIVE_NEAR_CALL) && defined(GB_ENABLE_NEAR_JUMPS) && defined(GB_NATIVE_CURSOR_PC) && defined(GB_ENABLE_NATIVE_HRAM_STACK) && defined(GB_ENABLE_NATIVE_CALL_STACK)\n'
    header+='#define GB_NATIVE_NEAR_CALL 1\nextern const uintptr_t gb9288_native_near_call_dispatch[5];\n__asm__(".equ GB_NATIVE_NEAR_CALL_ENABLED,1\\n");\n#else\n__asm__(".equ GB_NATIVE_NEAR_CALL_ENABLED,0\\n");\n#endif\n'
    header+='#if defined(GB_ENABLE_NATIVE_SELF_WAIT) && defined(GB_ENABLE_NATIVE_EVENTS) && defined(GB_ENABLE_NATIVE_POST_STEP_EVENTS) && defined(GB_ENABLE_TIGHT_DISPATCH)\n#define GB_NATIVE_SELF_WAIT 1\nextern const uintptr_t gb9288_native_self_wait_dispatch;\n__asm__(".equ GB_NATIVE_SELF_WAIT_ENABLED,1\\n");\n#else\n__asm__(".equ GB_NATIVE_SELF_WAIT_ENABLED,0\\n");\n#endif\n'
    header+=('#if defined(GB_ENABLE_NATIVE_REPEAT_LOOP) && defined(GB_NATIVE_CURSOR_PC) && '
             'defined(GB_ENABLE_MAPPED_DECODE) && defined(GB_ENABLE_LAZY_DECODE) && '
             'defined(GB_ENABLE_NATIVE_PLAIN_DECODE) && defined(GB_ENABLE_NEAR_JUMPS) && '
             '!defined(GB_DISABLE_FAST_MEMORY) && !defined(GB_ENABLE_NATIVE_JIT)\n')
    header+=f'#define GB_NATIVE_REPEAT_LOOP 1\n#define GB_NATIVE_REPEAT_MIN_STEPS {repeat_min_steps}\n'
    header+='extern const uintptr_t gb9288_native_repeat_dispatch[5];\n__asm__(".equ GB_NATIVE_REPEAT_LOOP_ENABLED,1\\n");\n#else\n__asm__(".equ GB_NATIVE_REPEAT_LOOP_ENABLED,0\\n");\n#endif\n'
    header+='#if defined(GB_ENABLE_NATIVE_MEMORY_POLL) && defined(GB_NATIVE_CURSOR_PC) && defined(GB_ENABLE_NATIVE_PLAIN_DECODE) && !defined(GB_DISABLE_FAST_MEMORY)\n'
    header+='#define GB_NATIVE_MEMORY_POLL 1\nextern const uintptr_t gb9288_native_memory_poll_dispatch;\n'
    header+='__asm__(".equ GB_NATIVE_MEMORY_POLL_ENABLED,1\\n");\n#else\n__asm__(".equ GB_NATIVE_MEMORY_POLL_ENABLED,0\\n");\n#endif\n'
    header+='#if defined(GB_ENABLE_NATIVE_MAP_BULK) && defined(GB_NATIVE_DEFERRED_DRAW) && defined(GB_ENABLE_BULK_TRANSFERS) && !defined(GB_DISABLE_FAST_LOOPS) && !defined(GB_DISABLE_FAST_MEMORY)\n'
    header+='#define GB_NATIVE_MAP_BULK 1\nextern const uintptr_t gb9288_native_map_bulk_dispatch;\n__asm__(".equ GB_NATIVE_MAP_BULK_ENABLED,1\\n");\n#else\n__asm__(".equ GB_NATIVE_MAP_BULK_ENABLED,0\\n");\n#endif\n'
    header+='#if defined(GB_ENABLE_NATIVE_COUNTED_LOOPS) && defined(GB_NATIVE_CURSOR_PC) && defined(GB_ENABLE_NATIVE_PLAIN_DECODE) && !defined(GB_DISABLE_FAST_MEMORY)\n'
    header+='#define GB_NATIVE_COUNTED_LOOPS 1\nextern const uintptr_t gb9288_native_counted_dispatch,gb9288_native_counted_precheck_dispatch[2];\n'
    header+='__asm__(".equ GB_NATIVE_COUNTED_LOOPS_ENABLED,1\\n");\n#else\n__asm__(".equ GB_NATIVE_COUNTED_LOOPS_ENABLED,0\\n");\n#endif\n'
    header+='#if defined(GB_ENABLE_FIXED_DECODE_PAGES) && defined(GB_ENABLE_MAPPED_DECODE) && defined(GB_ENABLE_FAST_FETCH) && defined(GB_ENABLE_LAZY_DECODE)\n'
    header+='#define GB_NATIVE_FIXED_DECODE_PAGES 1\n__asm__(".equ GB_NATIVE_FIXED_DECODE_PAGES_ENABLED,1\\n");\n#else\n__asm__(".equ GB_NATIVE_FIXED_DECODE_PAGES_ENABLED,0\\n");\n#endif\n'
    header+='#if defined(GB_ENABLE_PINNED_DECODE_PAGES) && defined(GB_NATIVE_FIXED_DECODE_PAGES)\n'
    header+='#define GB_NATIVE_PINNED_DECODE_PAGES 1\n__asm__(".equ GB_NATIVE_PINNED_DECODE_PAGES_ENABLED,1\\n");\n#else\n__asm__(".equ GB_NATIVE_PINNED_DECODE_PAGES_ENABLED,0\\n");\n#endif\n'
    header+='#if defined(GB_ENABLE_NATIVE_PINNED_BANKS) && defined(GB_NATIVE_PINNED_DECODE_PAGES)\n'
    header+='#define GB_NATIVE_PINNED_BANKS 1\nenum { GB_NATIVE_PINNED_BANK_COUNT=64, GB_NATIVE_BANK_PAGE_COUNT=64 };\n'
    header+='__asm__(".equ GB_NATIVE_PINNED_BANKS_ENABLED,1\\n");\n#else\n__asm__(".equ GB_NATIVE_PINNED_BANKS_ENABLED,0\\n");\n#endif\n'
    header+=('#if defined(GB_ENABLE_NATIVE_IDLE_SWITCH_DECODE) && defined(GB_ENABLE_NATIVE_IDLE_DECODE) && '
             'defined(GB_NATIVE_PINNED_DECODE_PAGES) && defined(GB_ENABLE_LARGE_DECODE_CACHE)\n')
    header+='#define GB_NATIVE_IDLE_SWITCH_DECODE 1\n__asm__(".equ GB_NATIVE_IDLE_SWITCH_DECODE_ENABLED,1\\n");\n#else\n__asm__(".equ GB_NATIVE_IDLE_SWITCH_DECODE_ENABLED,0\\n");\n#endif\n'
    header+='#if defined(GB_ENABLE_NATIVE_MBC3_BANK) && defined(GB_ENABLE_MAPPED_DECODE) && defined(GB_ENABLE_FAST_FETCH) && defined(GB_ENABLE_LAZY_DECODE) && !defined(GB_DISABLE_FAST_MEMORY)\n'
    header+='#define GB_NATIVE_MBC3_BANK 1\nextern const uintptr_t gb9288_native_mbc3_bank_dispatch,gb9288_native_mbc3_wrapper_dispatch[2];\n__asm__(".equ GB_NATIVE_MBC3_BANK_ENABLED,1\\n");\n#else\n__asm__(".equ GB_NATIVE_MBC3_BANK_ENABLED,0\\n");\n#endif\n'
    header+='#if defined(GB_ENABLE_NATIVE_MBC1_BANK) && defined(GB_NATIVE_MBC3_BANK)\n'
    header+='#define GB_NATIVE_MBC1_BANK 1\nextern const uintptr_t gb9288_native_mbc1_bank_dispatch;\n__asm__(".equ GB_NATIVE_MBC1_BANK_ENABLED,1\\n");\n#else\n__asm__(".equ GB_NATIVE_MBC1_BANK_ENABLED,0\\n");\n#endif\n'
    header+='#ifdef GB_ENABLE_NATIVE_BLOCKS\n__asm__(".equ GB_NATIVE_BLOCKS_ENABLED,1\\n");\n#else\n__asm__(".equ GB_NATIVE_BLOCKS_ENABLED,0\\n");\n#endif\n'
    header+='#if defined(GB_ENABLE_NATIVE_STACK_ACCESS) && defined(GB_ENABLE_FAST_FETCH) && defined(GB_ENABLE_NATIVE_PLAIN_DECODE)\n'
    header+='#define GB_NATIVE_STACK_ACCESS 1\nextern const uintptr_t gb9288_native_stack_read_dispatch[11],gb9288_native_stack_write_dispatch[7];\n'
    header+='extern const uintptr_t gb9288_native_push_byte_dispatch[3];\n'
    header+='__asm__(".equ GB_NATIVE_STACK_ACCESS_ENABLED,1\\n");\n#else\n__asm__(".equ GB_NATIVE_STACK_ACCESS_ENABLED,0\\n");\n#endif\n'
    header+='#if defined(GB_ENABLE_NATIVE_INDEXED_RECORD) && defined(GB_ENABLE_FAST_FETCH) && defined(GB_ENABLE_NATIVE_PLAIN_DECODE)\n'
    header+='#define GB_NATIVE_INDEXED_RECORD 1\nextern const uintptr_t gb9288_native_indexed_record_dispatch[2];\n'
    header+='#ifdef GB_NATIVE_WRAM_CALLS\nextern const uintptr_t gb9288_native_indexed_record_call_dispatch[2];\n#endif\n'
    header+='__asm__(".equ GB_NATIVE_INDEXED_RECORD_ENABLED,1\\n");\n#else\n__asm__(".equ GB_NATIVE_INDEXED_RECORD_ENABLED,0\\n");\n#endif\n'
    header+='#if defined(GB_ENABLE_NATIVE_STAT_WAIT) && defined(GB_NATIVE_DEFERRED_DRAW) && defined(GB_NATIVE_IDLE_SWITCH_DECODE) && defined(GB_ENABLE_NATIVE_PLAIN_DECODE)\n'
    header+='#define GB_NATIVE_STAT_WAIT 1\nextern const uintptr_t gb9288_native_stat_wait_dispatch;\n'
    header+='__asm__(".equ GB_NATIVE_STAT_WAIT_ENABLED,1\\n");\n#else\n__asm__(".equ GB_NATIVE_STAT_WAIT_ENABLED,0\\n");\n#endif\n'
    header+='#ifdef GB_ENABLE_SHORT_EXTENSIONS\n__asm__(".equ GB_NATIVE_SHORT_EXTENSIONS_ENABLED,1\\n");\n#else\n__asm__(".equ GB_NATIVE_SHORT_EXTENSIONS_ENABLED,0\\n");\n#endif\n'
    header+='#if defined(GB_ENABLE_NATIVE_VRAM) && defined(PEANUT_GB_PACKED_LCD)\n#define GB_NATIVE_ABSOLUTE_VRAM 1\nextern const uintptr_t gb9288_native_vram_absolute_dispatch;\n__asm__(".equ GB_NATIVE_VRAM_ENABLED,1\\n");\n#else\n__asm__(".equ GB_NATIVE_VRAM_ENABLED,0\\n");\n#endif\n'
    header+='#if defined(GB_ENABLE_NATIVE_LCD_READ) && defined(GB_NATIVE_STAT_WAIT)\n#define GB_NATIVE_LCD_READ 1\nextern const uintptr_t gb9288_native_lcd_read_dispatch[2],gb9288_native_stat_bit_wait_dispatch;\n__asm__(".equ GB_NATIVE_LCD_READ_ENABLED,1\\n");\n#else\n__asm__(".equ GB_NATIVE_LCD_READ_ENABLED,0\\n");\n#endif\n'
    header+='#if defined(GB_ENABLE_NATIVE_IME_CONTROL) && defined(GB_ENABLE_NATIVE_EVENTS) && defined(__BYTE_ORDER__) && __BYTE_ORDER__==__ORDER_LITTLE_ENDIAN__\n#define GB_NATIVE_IME_CONTROL 1\nextern const uintptr_t gb9288_native_ime_dispatch[3];\n__asm__(".equ GB_NATIVE_IME_CONTROL_ENABLED,1\\n");\n#else\n__asm__(".equ GB_NATIVE_IME_CONTROL_ENABLED,0\\n");\n#endif\n'
    header+='#if defined(GB_ENABLE_NATIVE_VRAM) && defined(GB_NATIVE_CURSOR_PC) && defined(GB_ENABLE_NATIVE_SHORT_SPECIAL_DECODE) && defined(GB_ENABLE_NATIVE_PLAIN_DECODE) && defined(GB_ENABLE_SLIM_DECODE) && defined(PEANUT_GB_PACKED_LCD) && defined(GB_ENABLE_SHORT_EXTENSIONS)\n#define GB_NATIVE_VRAM_COPY_LOOP 1\nextern const uintptr_t gb9288_native_vram_copy_dispatch;\n__asm__(".equ GB_NATIVE_VRAM_COPY_LOOP_ENABLED,1\\n");\n#else\n__asm__(".equ GB_NATIVE_VRAM_COPY_LOOP_ENABLED,0\\n");\n#endif\n'
    header+='#ifdef GB_PACKED_WORLD_TILE_EPOCHS\n__asm__(".equ GB_WORLD_TILE_EPOCHS_ENABLED,1\\n");\n#else\n__asm__(".equ GB_WORLD_TILE_EPOCHS_ENABLED,0\\n");\n#endif\n'
    header+='#ifdef GB_PACKED_WORLD_TILE_REPAIR\n__asm__(".equ GB_WORLD_TILE_REPAIR_ENABLED,1\\n");\n#else\n__asm__(".equ GB_WORLD_TILE_REPAIR_ENABLED,0\\n");\n#endif\n'
    header+='#ifdef GB_PACKED_WORLD_TILE_HISTORY\n__asm__(".equ GB_WORLD_TILE_HISTORY_ENABLED,1\\n");\n#else\n__asm__(".equ GB_WORLD_TILE_HISTORY_ENABLED,0\\n");\n#endif\n'
    header+='#ifdef GB_ENABLE_NATIVE_EVENTS\n__asm__(".equ GB_NATIVE_EVENTS_ENABLED,1\\n");\n#else\n__asm__(".equ GB_NATIVE_EVENTS_ENABLED,0\\n");\n#endif\n'
    header+='#if defined(GB_ENABLE_NATIVE_RESIDENT_EVENTS) && defined(GB_ENABLE_NATIVE_EVENTS) && defined(GB_ENABLE_FAST_FETCH) && defined(GB_ENABLE_TIGHT_DISPATCH) && defined(GB_NATIVE_CURSOR_PC)\n#define GB_NATIVE_RESIDENT_EVENTS 1\n__asm__(".equ GB_NATIVE_RESIDENT_EVENTS_ENABLED,1\\n");\n#else\n__asm__(".equ GB_NATIVE_RESIDENT_EVENTS_ENABLED,0\\n");\n#endif\n'
    header+='#if defined(GB_NATIVE_RESIDENT_EVENTS) && defined(GB_NATIVE_IME_CONTROL) && defined(GB_ENABLE_LCD_EVENT_BATCH)\n#define GB_NATIVE_CONTROL_WRITES 1\nextern const uintptr_t gb9288_native_control_write_dispatch[6];\n__asm__(".equ GB_NATIVE_CONTROL_WRITES_ENABLED,1\\n");\n#else\n__asm__(".equ GB_NATIVE_CONTROL_WRITES_ENABLED,0\\n");\n#endif\n'
    header+='#ifdef GB_ENABLE_IO_CHAINS\n__asm__(".equ GB_NATIVE_IO_CHAINS_ENABLED,1\\n");\n#else\n__asm__(".equ GB_NATIVE_IO_CHAINS_ENABLED,0\\n");\n#endif\n'
    header+='extern const uintptr_t gb9288_native_io_dispatch[33];\n'
    header+='extern const uintptr_t gb9288_native_pointer_dispatch[4];\n'
    header+='extern const uintptr_t gb9288_native_near_dispatch[10];\n'
    header+='extern const uintptr_t gb9288_native_stack_rows_dispatch;\n'
    near_indices={op:index+1 for index,(op,_) in enumerate(near_jumps)}
    header+='static const uint8_t gb_native_near_indices[256]={'+','.join(str(near_indices.get(op,0)) for op in range(256))+'};\n'
    specialized=set(near_indices)|{
        0x0a,0x19,0x1a,0x21,0x22,0x2a,0x2e,0x36,0x70,0x79,0x7d,0x7e,0xbd,0xc5,0xcb,0xcd,0xd5,0xd9,0xf3,0xfb,
        0xd1,0xe0,0xe2,0xea,0xf0,0xf1,0xf2,0xf5,0xf8,0xfa,
    }
    specialized.update(op for op in range(256) if (op&0xcf)==0x0b or (op&0xc7)==5)
    combined={pattern[0] for pattern in patterns}
    classes=[(LENGTHS[op]<<3)|(4 if op not in handlers or op in CONTROL else 0)|
             (2 if op in specialized else 0)|(1 if op in combined else 0) for op in range(256)]
    header+='#ifdef GB_ENABLE_NATIVE_PLAIN_DECODE\n'
    header+='enum { GB_DECODE_COMBINED=1, GB_DECODE_SPECIAL=2, GB_DECODE_BLOCK_END=4, GB_DECODE_LENGTH_SHIFT=3 };\n'
    header+='static const uint8_t gb_native_decode_class[256]={'+','.join(map(str,classes))+'};\n#endif\n'
    header+='extern const uintptr_t gb9288_native_cb_dispatch[256],gb9288_native_lazy_dispatch;\n'
    header+='extern const uintptr_t gb9288_native_delay16_dispatch[27],gb9288_native_delay8_dispatch[8];\n'
    header+='static const uint8_t gb9288_native_supported[256]={'+','.join('1' if op in handlers else '0' for op in range(256))+'};\n'
    header+='static const uint8_t gb_native_flow_end[256]={'+','.join('1' if op in CONTROL else '0' for op in range(256))+'};\n'
    offsets=[sum(p[0]<op for p in patterns) for op in range(257)]
    header+='static const uint16_t gb_native_super_offsets[257]={'+','.join(map(str,offsets))+'};\n'
    # Index every opcode pair, with a shared empty group for absent prefixes.
    # Each nonzero range packs the nine-bit first index and the run length.
    assert len(patterns)<=512
    lookup_groups=[[0]*16 for _ in range(256)]
    lookup_ranges=[[0]*16]
    start=0
    while start<len(patterns):
        first,next_op=patterns[start][:2]
        after=start+1
        while after<len(patterns) and patterns[after][:2]==patterns[start][:2]:
            after+=1
        assert after-start<128
        group=lookup_groups[first][next_op>>4]
        if not group:
            group=len(lookup_ranges)
            lookup_groups[first][next_op>>4]=group
            lookup_ranges.append([0]*16)
        lookup_ranges[group][next_op&15]=start|((after-start)<<9)
        start=after
    group_type='uint8_t' if len(lookup_ranges)<=256 else 'uint16_t'
    header+='#if defined(GB_ENABLE_SUPERINSTRUCTIONS) && !defined(GB_DISABLE_SUPERINSTRUCTIONS)\n'
    header+=f'static const {group_type} gb_native_super_groups[256][16]={{\n'
    header+=''.join('{'+','.join(map(str,row))+'},\n' for row in lookup_groups)+'};\n'
    header+=f'static const uint16_t gb_native_super_pairs[{len(lookup_ranges)}][16]={{\n'
    header+=''.join('{'+','.join(map(str,row))+'},\n' for row in lookup_ranges)+'};\n#endif\n'
    maximum_members=max(map(len,patterns))
    header+=f'enum {{ GB_NATIVE_SUPER_MAX_MEMBERS={maximum_members} }};\n'
    header+=f'static const uint8_t gb_native_super_suffix[{len(patterns)}][{maximum_members-2}]={{\n'
    header+=''.join('{'+','.join(map(str,p[2:] or [0]))+'},\n' for p in patterns)+'};\n'
    for name,values in [('lengths',LENGTHS),('super_second',[p[1] for p in patterns]),('super_count',[len(p) for p in patterns])]:
        header+=f'static const uint8_t gb_native_{name}[{len(values)}]={{'+','.join(map(str,values))+'};\n'
    header+=f'extern const uintptr_t gb9288_native_super_dispatch[{len(patterns)}];\n'
    header+='__asm__(\n'+''.join(json.dumps(line+'\n')+'\n' for line in out)+');\n'
    (ROOT/'src/generated/native_cpu.h').write_text(header,encoding='utf8')
    work=ROOT/'build/fullspeed/native-loop';work.mkdir(parents=True,exist_ok=True);(work/'native_cpu.s').write_text(assembly)
    print('Generated',len(handlers),'native CPU handlers and',len(patterns),'combined handlers')
if __name__=='__main__':main()
