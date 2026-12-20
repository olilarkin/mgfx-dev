"""Use a static MGFX CLI Ninja build as the dependency manifest."""
from pathlib import Path
import subprocess as sp, shlex, sys, os
from concurrent.futures import ThreadPoolExecutor

root = Path(__file__).resolve().parent
build = Path(sys.argv[1]).expanduser().resolve()
commands = sp.check_output(['ninja','-C',build,'-t','commands','mgfx_cli'],text=True).splitlines()
def compile_line(name):
    cmd = shlex.split(next(c for c in commands if ' -c ' in c and c.endswith('/'+name)))
    return cmd[cmd.index(next(f for f in cmd if f.startswith('-D'))):cmd.index('-MD')],Path(cmd[-1])
flags, source = compile_line('cli/raster.cpp')
core, runtime = compile_line('mgfx_js_runtime.cpp')
repo = source.parents[1]
link = shlex.split(commands[-1])
libs = link[link.index('-o')+2:]
if '&&' in libs: libs = libs[:libs.index('&&')]
out = root.parent/'build'
out.mkdir(exist_ok=True)
engine = os.environ.get('ENGINE','jsc')
if engine not in ('jsc','quickjs'): sys.exit('Use ENGINE=jsc or quickjs')
# The jsengine factory and MGFX backend selection are compiled in runtime.cpp.
# Put replacement objects before the static archives when using a QuickJS CLI.
extra = []
if engine == 'jsc':
    libs = [l for l in libs if not l.endswith(('libqjs.a','libjsengine.a'))]
    libs += ['-framework','JavaScriptCore']
    core = [f for f in core if f != '-DJSENGINE_QUICKJS'] + ['-DJSENGINE_JSC']
    if '-DMGFX_HAS_LABSOUND' in core: extra.append(runtime.with_name('mgfx_js_webaudio.cpp'))
    extra += [runtime,repo/'modules/jsengine/src/jsc/jsc_engine.mm']
elif '-DJSENGINE_QUICKJS' not in core:
    sys.exit('Use a QuickJS CLI build for ENGINE=quickjs')
def compile_object(path):
    dest = out/(path.name+'.o')
    arc = ['-fobjc-arc'] if path.name.startswith('mgfx_video') else []
    sp.run(['xcrun','clang++',*core,*arc,'-c',path,'-o',dest],cwd=build,check=True)
    return dest
with ThreadPoolExecutor(4) as pool:
    objects = list(pool.map(compile_object,extra))
flags = [f for f in flags if f not in ('-Werror','-fPIE','-Wpedantic')]
sp.run(['xcrun','clang++',*flags,'-fobjc-arc','-bundle','-Wl,-dead_strip',
        root/'Saver.mm',*objects,'-framework','ScreenSaver',*libs,'-o',out/'Mycelium'],cwd=build,check=True)
