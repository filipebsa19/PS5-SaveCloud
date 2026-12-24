"""Build the SaveCloud service with the original PS5 payload ABI and verified HTTPS."""
from pathlib import Path
import hashlib,json,os,subprocess,sys,urllib.request

ROOT=Path(__file__).resolve().parents[1]
BUILD=ROOT/'build'
BUILD.mkdir(exist_ok=True)
SDK=Path(os.environ.get('PS5_PAYLOAD_SDK',str(ROOT/'build/deps/ps5-payload-sdk')))
HB=Path(os.environ.get('PS5_HOMEBREW',SDK/'target/user/homebrew'))
TOOLS=Path(os.environ['PS5_LLVM_BIN'])
if not (SDK/'target/include/ps5/kernel.h').is_file():raise SystemExit('Extract PS5 Payload SDK v0.50 into build/deps first')
if not (HB/'lib/libcurl.a').is_file():raise SystemExit('Extract the PS5 pacbrew development libraries first')

def header(path,name,output):
    data=path.read_bytes()+(bytes(1) if name=="savecloud_phone_html" else b"")
    rows=[','.join(f'0x{x:02x}' for x in data[i:i+24]) for i in range(0,len(data),24)]
    value='static unsigned char '+name+'[]={\n'+',\n'.join(rows)+'\n};\nstatic const unsigned '+name+'_len='+str(len(data))+';\n'
    if not output.exists() or output.read_text()!=value:output.write_text(value)

ca=BUILD/'cacert.pem'
if not ca.is_file():urllib.request.urlretrieve('https://curl.se/ca/cacert.pem',ca)
assert ca.read_bytes().count(b'-----BEGIN CERTIFICATE-----')>20
header(ca,'savecloud_ca_pem',ROOT/'src/savecloud_ca.h')
header(ROOT/'src/savecloud_phone.html','savecloud_phone_html',ROOT/'src/savecloud_phone.h')
header(ROOT/'src/savecloud_ui.html' ,'savecloud_ui_html',ROOT/'src/savecloud_ui.h')
ui=(ROOT/'src/ui.html').read_text().replace('__VERSION__','SaveCloud 1.0.0')
ui=ui.replace('"__I18N_DICTIONARIES__";', '\n'.join(p.read_text() for p in (ROOT/'src/i18n').glob('*.js')))
(BUILD/'legacy-ui.html').write_text(ui)
header(BUILD/'legacy-ui.html','src_ui_html',ROOT/'src/ui.h')

flags=['-target','x86_64-sie-ps5','-fvisibility-nodllstorageclass=default','-isysroot',str(SDK),
       '-isystem',str(SDK/'target/include'),'-I'+str(ROOT/'src'),'-I'+str(HB/'include'),
       '-O2','-std=gnu11','-D_BSD_SOURCE','-DCURL_STATICLIB','-DGARLIC_VERSION="SaveCloud-1.0.0"',
       '-fno-stack-protector','-fno-plt','-femulated-tls','-ffunction-sections','-fdata-sections']
sources=[ROOT/'src/main.c',ROOT/'src/miniz_tinfl.c',ROOT/'src/sqlite3.c',
         ROOT/'src/savecloud_sources.c',ROOT/'src/savecloud_events.c',ROOT/'src/savecloud_recovery.c',ROOT/'src/savecloud_identity.c',ROOT/'src/savecloud_online.c',ROOT/'src/savecloud_drive.c',*sorted((ROOT/'src/CMP').glob('*.c'))]
objects=[]
for source in sources:
    target=BUILD/(source.stem+'.o')
    extra=['-DSQLITE_OMIT_LOAD_EXTENSION','-DSQLITE_THREADSAFE=0','-DSQLITE_OMIT_WAL','-w'] if source.name=='sqlite3.c' else ['-Wall','-Wextra','-Wno-unused-parameter','-Wno-deprecated-declarations']
    dependencies=[source,Path(__file__)] + ([] if source.name=='sqlite3.c' else list((ROOT/'src').rglob('*.h')) + list((ROOT/'src').glob('*.inc')))
    if target.exists() and target.stat().st_mtime>max(p.stat().st_mtime for p in dependencies):
        objects.append(target);continue
    print('CC',source.relative_to(ROOT),flush=True)
    subprocess.run([str(TOOLS/'clang'),*flags,*extra,'-c',str(source),'-o',str(target)],check=True)
    objects.append(target)
elf=BUILD/'ps5-savecloud.elf'
libs=['minizip','curl','psl','ssl','crypto','zstd','z']
command=[str(TOOLS/'ld.lld'),'-m','elf_x86_64','-pie','-T',str(SDK/'ldscripts/elf_x86_64.x'),
         '--eh-frame-hdr','-z','max-page-size=0x4000','-mllvm','-emulated-tls','--hash-style=gnu','--gc-sections',
         '-o',str(elf),str(SDK/'target/lib/crt1.o'),*map(str,objects),'-L'+str(SDK/'target/lib'),'-L'+str(HB/'lib'),
         '--start-group',*['-l'+name for name in libs],'-lc','--end-group',
         '-lkernel_sys','-lkernel','-lSceSystemService','-lSceUserService','-lSceFsInternalForVsh',
         '-lSceRegMgr','-lSceNet','-lSceLibcInternal']
print('LINK SaveCloud',flush=True)
subprocess.run(command,check=True)
report=dict(artifact=elf.name,bytes=elf.stat().st_size,sha256=hashlib.sha256(elf.read_bytes()).hexdigest(),
            upstream='earthonion/garlic-savemgr',upstream_commit='c1b43cbd3ad7b1f89a974e521655ecb22051be91',
            ca_bundle_sha256=hashlib.sha256(ca.read_bytes()).hexdigest(),sdk='ps5-payload-sdk v0.50',
            direct_google_drive=True,https_certificate_validation=True,console_tested=False,protected_recovery_points=True,generic_game_identity=True,version_history_preserved=True,online_catalogue_identity=True,universal_save_conversion=False,verified_edition_pairs=[["PPSA38500","PPSA01547"]])
(BUILD/'manifest.json').write_text(json.dumps(report,indent=2)+'\n')
print(json.dumps(report,indent=2),flush=True)
