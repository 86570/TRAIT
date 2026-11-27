# -*- coding: utf-8 -*-
"""把专用浏览器打包成单文件 exe（PyInstaller，onefile，带窗口、不带控制台）。"""
import io
import os
import subprocess
import sys

HERE = r'D:\xinyuyan\11.11\TRAIT浏览器'
SRC = os.path.join(HERE, '源码')
BIN = os.path.join(HERE, '可执行程序')
BUILD = os.path.join(HERE, 'build')


def main():
    name = 'trait_browser'
    cmd = [
        sys.executable, '-m', 'PyInstaller',
        '--noconfirm', '--clean',
        '--onefile', '--windowed',
        '--name', name,
        '--distpath', BIN,
        '--workpath', BUILD,
        '--specpath', BUILD,
        '--paths', SRC,
        os.path.join(SRC, 'zhu.py'),
    ]
    print(' '.join(cmd))
    r = subprocess.run(cmd, cwd=HERE)
    if r.returncode != 0:
        print('打包失败', r.returncode)
        return r.returncode
    exe = os.path.join(BIN, name + '.exe')
    print('产物:', exe, '%.1f MB' % (os.path.getsize(exe) / 1048576))
    return 0


if __name__ == '__main__':
    raise SystemExit(main())
