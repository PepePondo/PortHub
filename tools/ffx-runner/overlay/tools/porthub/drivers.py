"""Optional PortHub graphics loader. The driver itself is selected at setup."""
from pathlib import Path
import subprocess

ADRENO = '8fae8ce254dfc1344527e05301e43f37dea2df80'
LINKER = 'aa3975893d83ef1bc84c321ec60c65fbf1287887'


def build(source, clang, output, tmp):
    root, libs, work = Path(source), Path(output), Path(tmp)
    ns = root / 'lib/linkernsbypass'
    for repo, revision in ((root, ADRENO), (ns, LINKER)):
        git = ['git', '-C', str(repo)]
        if subprocess.check_output(git + ['rev-parse', 'HEAD'], text=True).strip() != revision:
            raise ValueError('Review the driver loader source before updating it')
        if subprocess.check_output(git + ['status', '--porcelain']):
            raise ValueError('Use an unchanged checkout for the driver loader')
    work.mkdir(parents=True, exist_ok=True)
    libs.mkdir(parents=True, exist_ok=True)
    common = ['--target=aarch64-linux-android26', '-O2', '-fPIC']
    cxx = [Path(clang).with_name('clang++.exe'), *common, '-std=c++20', '-fvisibility=hidden',
           '-I', root / 'include', '-I', root, '-I', ns]
    shared = ['-shared', '-s', '-Wl,-z,max-page-size=16384']
    objects = []
    for name in ('android_linker_ns', 'elf_soname_patcher'):
        obj = work / (name + '.o')
        subprocess.run([*cxx, '-c', ns / (name + '.cpp'), '-o', obj], check=True)
        objects.append(obj)
    for name, sources in (
        ('libhook_impl.so', [root / 'src/hook/hook_impl.cpp']),
        ('libffxdriver.so', [root / 'src/driver.cpp', Path(__file__).with_name('driver.cpp')]),
    ):
        subprocess.run([*cxx, *shared, '-static-libstdc++', '-Wl,-soname,' + name,
                        *sources, *objects, '-o', libs / name, '-landroid', '-ldl', '-llog'], check=True)
    subprocess.run([clang, *common, *shared, '-Wl,-soname,libmain_hook.so', '-Wl,-z,global',
                    '-x', 'c', root / 'src/hook/main_hook.c', '-x', 'none', libs / 'libhook_impl.so',
                    '-o', libs / 'libmain_hook.so'], check=True)
