"""Package the tested D300 application, original demo and license notices."""
import hashlib
import json
from pathlib import Path
import zipfile

ROOT = Path(__file__).resolve().parents[1]


def main():
    dist = ROOT / 'dist'
    exe = dist / 'gameboy.exe'
    version = (ROOT / 'VERSION').read_text(encoding='utf-8').strip()
    report = json.loads((ROOT / 'build/native/build-report.json').read_text(encoding='utf-8'))
    checksum = hashlib.sha256(exe.read_bytes()).hexdigest()
    if checksum != report['d300_sha256']:
        raise SystemExit('Run python build.py to refresh the D300 executable and its build report')
    manifest = dist / 'SHA256SUMS.txt'
    manifest.write_text(f'{checksum}  {exe.name}\n', encoding='utf-8')
    instructions = dist / '使用说明.txt'
    instructions.write_text(f'''gameboy {version} · 步步高 9288S

gameboy.exe 是设备的 D300 下载应用。通过原机的下载和应用注册流程安装，分类选「娱乐」。更新时使用已登记应用在 A:\\系统\\程序\\ 下的原路径。

将自己准备的 GB ROM 放在 A:\\ 或其子目录。点上方画面，或点手柄右上角三横线并选「选择 ROM」，即可打开系统文件选择器。随包的 9288S-demo.gb 是原创诊断 ROM。

方向键移动，确定为 A，返回为 B。也可使用触屏手柄。默认每两帧送屏一次，声音可在菜单中开启。

在游戏内存档后，回到模拟器菜单选「保存进度」或「保存并退出」。存档为 ROM 同目录、同名的 .SAV，.BAK 保留前一份存档。
''', encoding='utf-8')
    target = dist / f'9288S-GB-{version}.zip'
    header = (ROOT / 'third_party/peanut_gb/peanut_gb.h').read_text(encoding='utf-8')
    with zipfile.ZipFile(target, 'w', zipfile.ZIP_DEFLATED) as archive:
        for source, name in (
            (exe, exe.name), (manifest, manifest.name), (instructions, instructions.name),
            (ROOT / 'assets/9288S-demo.gb', '9288S-demo.gb'),
            (ROOT / 'LICENSE', 'LICENSE'), (ROOT / 'NOTICE.md', 'NOTICE.md'),
            (ROOT / 'sdk/LICENSE', 'licenses/SDK-LICENSE'), (ROOT / 'sdk/NOTICE.md', 'licenses/SDK-NOTICE.md'),
            (ROOT / 'docs/VALIDATION.md', 'docs/VALIDATION.md'), (ROOT / 'docs/media/demo.png', '界面预览.png'),
        ):
            archive.write(source, name)
        archive.writestr('licenses/Peanut-GB-LICENSE.txt', header[:header.index('*/') + 2] + '\n')
    with zipfile.ZipFile(target) as archive:
        if archive.testzip() or hashlib.sha256(archive.read(exe.name)).hexdigest() != checksum:
            raise SystemExit('Packaged D300 checksum verification failed')
    print(target, target.stat().st_size, 'bytes')
    print('EXE SHA256', checksum)


if __name__ == '__main__':
    main()
