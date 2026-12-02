"""Run the real application logic as ARM code with mocked GPIO/timer registers.
Requires: pip install unicorn pyelftools; Keil ARM Compiler 6.
Usage: python tests/run_tests.py [path/to/ARMCLANG/bin]
"""
from pathlib import Path
import subprocess
import sys
from elftools.elf.elffile import ELFFile
from unicorn import Uc, UC_ARCH_ARM, UC_MODE_THUMB, UC_MODE_MCLASS
from unicorn.arm_const import UC_ARM_REG_SP, UC_ARM_REG_LR, UC_ARM_REG_R0

here = Path(__file__).resolve().parent
compiler = Path(sys.argv[1]) if len(sys.argv) > 1 else Path('D:/72650/Documents/STM32/ARM/ARMCLANG/bin')
results = []
for period, fixed in ((2, None), (4, None), (4, 0), (4, 200), (4, 400), (4, 800)):
    label = f'{period}s' if fixed is None else f'fixed_{fixed}'
    obj = here / f'test_{label}.o'
    axf = here / f'test_{label}.axf'
    extra = [] if fixed is None else ['-DFIXED_DUTY_TEST=1', f'-DFIXED_CCR1={fixed}']
    subprocess.run([str(compiler/'armclang.exe'), '--target=arm-arm-none-eabi', '-mcpu=cortex-m4',
                    '-mfloat-abi=soft', '-std=c99', '-O1', '-Wall', '-Wextra', '-Werror',
                    '-DEMULATED_TEST', '-Dmain=test_entry', f'-DBREATH_PERIOD_SECONDS={period}',
                    *extra, '-c', str(here/'test_app.c'), '-o', str(obj)], check=True)
    subprocess.run([str(compiler/'armlink.exe'), str(obj), '--entry=test_entry', '--ro_base=0x10000',
                    '--rw_base=0x20000000', '--no_scanlib', '-o', str(axf)], check=True)
    uc = Uc(UC_ARCH_ARM, UC_MODE_THUMB | UC_MODE_MCLASS)
    uc.mem_map(0x10000, 0x10000)
    uc.mem_map(0x20000000, 0x10000)
    with axf.open('rb') as f:
        elf = ELFFile(f)
        # Load at execution addresses, performing the C runtime data copy.
        for section in elf.iter_sections():
            if section['sh_flags'] & 2 and section['sh_type'] != 'SHT_NOBITS':
                uc.mem_write(section['sh_addr'], section.data())
        entry = elf.header['e_entry']
    uc.reg_write(UC_ARM_REG_SP, 0x2000FFF0)
    uc.reg_write(UC_ARM_REG_LR, 0x1FFF1)
    uc.emu_start(entry | 1, 0x1FFF0, count=10000000)
    status = uc.reg_read(UC_ARM_REG_R0)
    from unicorn.arm_const import UC_ARM_REG_PC
    assert uc.reg_read(UC_ARM_REG_PC) == 0x1FFF0, 'Test did not return'
    assert status == 0, f'{label} failed at test_app.c line {status}'
    results.append(f'PASS {label}: ' + ('fixed CCR held for 10s despite key events' if fixed is not None else 'boot hold, press/release debounce, bounce, long hold, mode cycle, blink, both full ramps, missed sampling, tick wraparound, effect catch-up'))
    obj.unlink()
    axf.unlink()
(here/'results.txt').write_text('\n'.join(results)+'\n', encoding='utf-8')
print('\n'.join(results))
