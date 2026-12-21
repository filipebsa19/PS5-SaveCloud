"""Build an installer from a fresh local native build. Never use a deployed folder."""
from pathlib import Path
import subprocess, zipfile, os, sys
root = Path(__file__).resolve().parent / 'local/service'
app = root.parent / 'app/dist/PPSA99370'
build = root / 'build/native-installer'
output = root.parent / 'dist'
for directory in (build, output):
    directory.mkdir(parents=True, exist_ok=True)
release = output / 'PS5-SaveCloud-App.zip'
external = '--installer-only' in sys.argv
if not external:
    if not (app/'eboot.bin').is_file() or not (app/'strings/payloads/ps5-savecloud.elf').is_file():
        raise SystemExit('Build the app and service first')
    with zipfile.ZipFile(release,'w',zipfile.ZIP_DEFLATED,compresslevel=6) as archive:
        for p in sorted(app.rglob('*')):
            if p.is_symlink():
                raise SystemExit(f'Unexpected link: {p}')
            if not p.is_file():
                continue
            name = p.relative_to(app).as_posix()
            if not (name in {'eboot.bin','strings/payloads/ps5-savecloud.elf','sce_sys/param.json'}
                    or name.startswith(('assets/','sce_module/','sce_sys/'))):
                raise SystemExit(f'Unexpected file: {name}')
            if any(x in name.lower() for x in ('oauth','private','google.json','cloud.json','token.json','.zip','.tsv','.log')):
                raise SystemExit(f'Unexpected file: {name}')
            archive.write(p,'PPSA99370/'+name)
sdk_l = os.environ['PS5_PAYLOAD_SDK']
hb = os.environ.get('PS5_HOMEBREW',sdk_l+'/target/user/homebrew')
tools = os.environ['PS5_LLVM_BIN']
def linux(path): return str(path)
def run(*args): subprocess.run(list(map(str,args)),check=True)
assembly=build/'archive.S'
if not external: assembly.write_text('.section .rodata.sc_app,"a",@progbits\n.global sc_app_archive_start\n.global sc_app_archive_end\nsc_app_archive_start:\n.incbin "'+linux(release)+'"\nsc_app_archive_end:\n.section .note.GNU-stack,"",@progbits\n')
if external: root = Path(__file__).resolve().parent / 'service'
source=linux(root/'src/savecloud_installer.c')
obj=linux(build/'installer.o'); blob=linux(build/'archive.o')
bootstrap=linux(build/'bootstrap.o')
flags=['-target','x86_64-sie-ps5','-fvisibility-nodllstorageclass=default','-isysroot',sdk_l,
       '-isystem',sdk_l+'/target/include','-I'+hb+'/include','-O2','-std=gnu11',
       '-fno-stack-protector','-fno-plt','-femulated-tls','-ffunction-sections','-fdata-sections',
       '-Wall','-Wextra','-Werror']
if external: flags.append('-DSC_EXTERNAL_PACKAGE')
run(tools+'/clang',*flags,'-c',source,'-o',obj)
run(tools+'/clang',*flags,'-c',linux(root/'src/savecloud_bootstrap.c'),'-o',bootstrap)
if not external: run(tools+'/clang','-target','x86_64-sie-ps5','-c',linux(assembly),'-o',blob)
elf=output/('PS5-SaveCloud-Installer.elf' if external else 'PS5-SaveCloud-Instalar.elf')
run(tools+'/ld.lld','-m','elf_x86_64','-pie','-T',sdk_l+'/ldscripts/elf_x86_64.x',
    '--eh-frame-hdr','-z','max-page-size=0x4000','-mllvm','-emulated-tls','--hash-style=gnu',
    '--gc-sections','-o',linux(elf),sdk_l+'/target/lib/crt1.o',obj,bootstrap,*([] if external else [blob]),
    '-L'+sdk_l+'/target/lib','-L'+hb+'/lib','--start-group','-lminizip','-lz','-lc',
    '--end-group','-lkernel_sys','-lkernel','-lSceLibcInternal','-lSceNet')
print(elf)
