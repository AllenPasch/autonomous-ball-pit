"""Run the two board-side M3 faults on a BALL_PIT_USART ELF (Unicorn and pyelftools)."""
import struct
import sys
from pathlib import Path

from elftools.elf.elffile import ELFFile
from unicorn import Uc, UC_ARCH_ARM, UC_HOOK_CODE, UC_MODE_MCLASS, UC_MODE_THUMB
from unicorn.arm_const import UC_ARM_REG_LR, UC_ARM_REG_PC, UC_ARM_REG_R0, UC_ARM_REG_R1, UC_ARM_REG_R2, UC_ARM_REG_SP


def run(image):
    cpu = Uc(UC_ARCH_ARM, UC_MODE_MCLASS | UC_MODE_THUMB)
    cpu.mem_map(0x08000000, 256 * 1024)  # GD32F103RC flash
    cpu.mem_map(0x20000000, 48 * 1024)   # SRAM
    cpu.mem_map(0x40010000, 0x2000)      # GPIOA, including its input register
    with image.open('rb') as src:
        elf = ELFFile(src)
        symbols = {s.name: s['st_value'] for s in elf.get_section_by_name('.symtab').iter_symbols()}
        ring_size = elf.get_section_by_name('.symtab').get_symbol_by_name('rx_buffer_L')[0]['st_size']
        # Use the vendor HAL layout from this build's debug info.
        uart = next(d for cu in elf.get_dwarf_info().iter_CUs() for d in cu.iter_DIEs()
                    if d.tag == 'DW_TAG_variable' and d.attributes.get('DW_AT_name')
                    and d.attributes['DW_AT_name'].value == b'huart2')
        while uart.tag != 'DW_TAG_structure_type':
            uart = uart.get_DIE_from_attribute('DW_AT_type')
        dma_member = next(d for d in uart.iter_children() if d.attributes.get('DW_AT_name')
                          and d.attributes['DW_AT_name'].value == b'hdmarx')
        offset = dma_member.attributes['DW_AT_data_member_location']
        if offset.form.startswith('DW_FORM_block'):
            from elftools.dwarf.dwarf_expr import DWARFExprParser
            op, = DWARFExprParser(elf.get_dwarf_info().structs).parse_expr(offset.value)
            assert op.op_name == 'DW_OP_plus_uconst'
            dma_offset = op.args[0]
        else:
            dma_offset = offset.value
        for segment in elf.iter_segments():
            if segment['p_type'] == 'PT_LOAD' and segment['p_filesz']:
                cpu.mem_write(segment['p_vaddr'], segment.data())

    return_pc = 0x0803fff0

    def call(name, *args, must_return=True):
        cpu.reg_write(UC_ARM_REG_SP, 0x2000bef0)
        cpu.reg_write(UC_ARM_REG_LR, return_pc | 1)
        for reg, value in zip((UC_ARM_REG_R0, UC_ARM_REG_R1, UC_ARM_REG_R2), args):
            cpu.reg_write(reg, value)
        cpu.emu_start(symbols[name] | 1, return_pc, count=2000)
        if must_return:
            assert cpu.reg_read(UC_ARM_REG_PC) == return_pc, name

    def read(name, size):
        return int.from_bytes(cpu.mem_read(symbols[name], size), 'little')

    # Feed the production USART2 idle/DMA receiver one completed frame at a time.
    dma_regs = 0x20009600
    cpu.mem_write(symbols['huart2'] + dma_offset, struct.pack('<I', symbols['hdma_usart2_rx']))
    cpu.mem_write(symbols['hdma_usart2_rx'], struct.pack('<I', dma_regs))
    ring_pos = 0

    def receive(steer, speed, tick, corrupt=False, header=0xabcd):
        nonlocal ring_pos
        checksum = (header ^ steer ^ speed ^ int(corrupt)) & 0xffff
        frame = struct.pack('<HhhH', header, steer, speed, checksum)
        cpu.mem_write(symbols['rx_buffer_L'] + ring_pos, frame)
        ring_pos = (ring_pos + len(frame)) % ring_size
        cpu.mem_write(dma_regs + 4, struct.pack('<I', ring_size - ring_pos))  # DMA_CNDTR
        cpu.mem_write(symbols['uwTick'], struct.pack('<I', tick))
        call('usart2_rx_check')
        return frame

    # Model an already enabled wheel. The firmware repository also tests its actual speed trajectory.
    cpu.mem_write(symbols['enable'], b'\x01')
    cpu.mem_write(symbols['pwml'], struct.pack('<i', 200))
    for i in range(129):  # The last accepted command wraps to slot zero of the 128-entry trace.
        steer, speed, last_tick = -i, 100 + i, 20 * i
        frame = receive(steer, speed, last_tick)
        assert bytes(cpu.mem_read(symbols['commandL'], 8)) == frame
    for step in range(1, 162):
        if step == 120:
            receive(0, 777, last_tick + step * 5, corrupt=True)
        call('handleTimeout')
        assert read('timeoutFlgSerial', 1) == (step == 161)
        assert read('ctrlModReq', 1) == 2 and read('ballPitStop', 1) == (214 if step == 161 else 0)
    trace_build = 'ramp_trace' in symbols
    assert ('accepted_count' in symbols) == trace_build
    assert ('accepted_frames' in symbols) == trace_build
    if trace_build:
        assert read('accepted_count', 4) == 129
        assert bytes(cpu.mem_read(symbols['accepted_frames'], 8)) == struct.pack('<Ihh', last_tick, steer, speed)
    # Hard stop through the same DMA ring; a bad frame cannot start a stop or refresh the watchdog.
    accepted = receive(0, 0, last_tick + 1000, header=0xabce)
    assert accepted == bytes.fromhex('ce ab 00 00 00 00 ce ab')
    assert bytes(cpu.mem_read(symbols['commandL'], 8)) == accepted
    for step in range(1, 162):
        if step == 50:
            receive(0, 1, last_tick + 1250, header=0xabce)
        if step == 120:
            receive(0, 0, last_tick + 1600, corrupt=True, header=0xabce)
        call('handleTimeout')
        assert read('timeoutFlgSerial', 1) == (step == 161) and read('ctrlModReq', 1) == 2
    assert bytes(cpu.mem_read(symbols['commandL'], 8)) == accepted
    if trace_build:
        assert read('accepted_count', 4) == 130
        assert struct.unpack('<IhhH', cpu.mem_read(symbols['accepted_frames'] + 12, 10)) == (last_tick+1000, 0, 0, 0xabce)
    cpu.mem_write(symbols['pwml'], bytes(4))
    for elapsed in (0, 499, 500):  # standstill qualification across the millisecond clock wrap
        cpu.mem_write(symbols['uwTick'], struct.pack('<I', (0xffffff00 + elapsed) & 0xffffffff))
        call('handleTimeout')
        assert read('ctrlModReq', 1) == (2 if elapsed < 500 else 0)
    print('Silent UART: hard braking at service 161, then OPEN_MODE after 500 ms at reported standstill.')

    # Leave the actual GPIO high. Stop at the second pin read, the first iteration of the blocking wait.
    cpu.mem_write(symbols['enable'], bytes([1]))
    cpu.mem_write(0x40010808, struct.pack('<I', 2))  # button is PA1 in this build
    pin_reads = []

    def observe_pin(emu, address, size, data):
        pin_reads.append(read('enable', 1))
        if len(pin_reads) == 2:
            emu.emu_stop()

    pin_read = symbols['HAL_GPIO_ReadPin'] & ~1
    hook = cpu.hook_add(UC_HOOK_CODE, observe_pin, begin=pin_read, end=pin_read)
    call('poweroffPressCheck', must_return=False)
    assert pin_reads == [1, 0], pin_reads
    cpu.hook_del(hook)
    cpu.emu_start(cpu.reg_read(UC_ARM_REG_PC) | 1, return_pc, count=2000)
    assert read('enable', 1) == 0 and cpu.reg_read(UC_ARM_REG_PC) != return_pc
    cpu.mem_write(0x40010808, bytes(4))  # release after the held-button interval
    shutdown = symbols['poweroff'] & ~1
    cpu.emu_start(cpu.reg_read(UC_ARM_REG_PC) | 1, shutdown, count=1000)
    assert cpu.reg_read(UC_ARM_REG_PC) == shutdown and read('enable', 1) == 0
    print('Held power button: drive disabled before and throughout the wait; release takes the shutdown path.')


if __name__ == '__main__':
    run(Path(sys.argv[1]))
