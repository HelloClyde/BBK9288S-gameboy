"""Package the tested D300 application, original demo and license notices."""
import hashlib
import json
from pathlib import Path
import zipfile

ROOT = Path(__file__).resolve().parents[1]


def add_file(archive, name, contents):
    entry = zipfile.ZipInfo(name)
    entry.create_system = 3
    entry.external_attr = 0o100644 << 16
    archive.writestr(entry, contents, compress_type=zipfile.ZIP_DEFLATED)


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

机身方向键移动，「确定」对应 A，「退出」对应 B。可以按住方向键再按 A 或 B。触屏手柄也可操作方向和 A/B，底部是 START 和 SELECT。游戏中点手柄右上角的三横线可暂停并打开菜单。

默认每两帧送屏一次，声音可在菜单中开启。

暂停菜单的「保存快照」记录当前画面和游戏状态。「恢复快照」会从该位置继续运行，重启应用后加载同一个 ROM 也可恢复。每个 ROM 有一个快照槽，再次保存会更新该槽。两个轮换写入的快照文件位于 ROM 同目录，文件名以 .STA 和 .STB 结尾。

「退出游戏」会照常写入游戏内存档。存档为 ROM 同目录、同名的 .SAV，.BAK 保留上一份存档。恢复快照也会恢复当时的卡带存档区，再退出时会按恢复后的状态写盘。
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
            add_file(archive, name, source.read_bytes())
        peanut_license = header[:header.index('*/') + 2] + '\n'
        add_file(archive, 'licenses/Peanut-GB-LICENSE.txt', peanut_license.encode('utf-8'))
    with zipfile.ZipFile(target) as archive:
        if archive.testzip() or hashlib.sha256(archive.read(exe.name)).hexdigest() != checksum:
            raise SystemExit('Packaged D300 checksum verification failed')
    print(target, target.stat().st_size, 'bytes')
    print('EXE SHA256', checksum)


if __name__ == '__main__':
    main()
