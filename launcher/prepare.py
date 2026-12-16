# OpenJamboree setup step: builds Super Mario Party Jamboree on the player's PC from THEIR OWN copy.
# Run by the start screen (OpenJamboree.exe, Game files), by the Recomp Launcher (the "prepare" in recomplauncher.json), or
# by hand:
#   python launcher/prepare.py --game <game .nsp/.xci, or a folder with exefs/ and romfs/> [--keys prod.keys] [--data <folder>]
#
# Nothing from Nintendo is in the release or downloaded by it. The keys and the game never leave the PC.
# Prints "progress <0..1> <text>" lines. Exit 0 = the game is ready. On a failure the reason is the last line printed
# (the Recomp Launcher shows the last 10 lines).
#
# Layout, all under <data> (the launcher's {data}, else recompdata/ in the release folder):
#   dump/   exefs/ + romfs/ unpacked from a .nsp/.xci (a picked folder is used where it is instead)
#   game/   Jamboree.exe, Jamboree_code.dll, Jamboree.ini, Jamboree_data/save, caches
# Based on launcher/prepare.py from the Fulixts/OpenJamboree fork.
import argparse, hashlib, json, os, re, shutil, subprocess, sys, tempfile

HERE = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))   # the release folder ({install})
RECOMPILER = os.path.join(HERE, 'recompiler')                        # switchrecomp.py and bin/ (the built runtime)
DEPS = os.path.join(HERE, 'deps')                                    # what setup downloads: gcc/, lib/ (SDL3), python/
WIN = os.name == 'nt'
GAME = 'Jamboree'
TITLE = '0100965017338000'
# exefs/main of each game version this port builds: the port is made for the game's code 1.1.0. Newer copies of the
# base game already have it (title version 0, shown as 1.1.0); older ones (1.0.0, the launch build) get it from the
# 1.1.0 update, which setup then applies. Later updates (2.x) change the code, and the port's version-specific fixes
# don't fit them yet. Known by the file's SHA-256 or by the NSO build ID (the same code however the file was packed).
KNOWN_MAIN = {
    '3d58c3215ca0e8e8c13d2150fc075f3a944e11a201f012d466ae5c0502884af8': '1.1.0',
}
KNOWN_BUILD_ID = {
    '5a7a58268e5f214883526141dbe4bf2ed2ccc691': '1.1.0',
}
SUPPORTED = '1.1.0'
VULKAN_SHARED_SHADER_ARCHIVES = (
    'bq.nx.bea', 'flow~op.nx.bea', 'menu~menu00.nx.bea', 'menu~menu01.nx.bea',
    'libbex~libbexgfx~libexgfx_resident.nx.bea',
)
VULKAN_SHADER_PROFILES = {
    'lumber-tumble': VULKAN_SHARED_SHADER_ARCHIVES + (
        'mgm~mgm00.nx.bea', 'mgm~mgmet.nx.bea', 'mgm~mgm01.nx.bea', 'mg~mg0101.nx.bea',
        'chara~npc017.nx.bea', 'chara~npc003.nx.bea', 'chara~npc036.nx.bea',
        'chara~npc097.nx.bea', 'chara~npc116.nx.bea',
    ),
    'galleria': VULKAN_SHARED_SHADER_ARCHIVES + (
        'bd~bd00.nx.bea', 'bd~bd05.nx.bea', 'mgm~mgm00.nx.bea', 'chara~pc03.nx.bea',
        'chara~npc003.nx.bea', 'chara~pc50.nx.bea', 'chara~pc58.nx.bea', 'object~obj06_star.nx.bea',
        'chara~npc048.nx.bea', 'chara~npc067.nx.bea', 'chara~npc051.nx.bea',
        'chara~npc001.nx.bea', 'chara~npc027.nx.bea', 'chara~pc06.nx.bea',
    ),
    'goomba-lagoon': VULKAN_SHARED_SHADER_ARCHIVES + (
        'bd~bd00.nx.bea', 'bd~bd01.nx.bea', 'chara~pc03.nx.bea', 'chara~pc50.nx.bea',
        'chara~pc58.nx.bea', 'chara~npc001.nx.bea', 'chara~npc003.nx.bea', 'chara~npc007.nx.bea',
        'chara~npc028.nx.bea', 'chara~npc036.nx.bea', 'chara~npc051.nx.bea',
        'object~obj06_star.nx.bea', 'mg~mgResult.nx.bea',
    ),
    'raceway': VULKAN_SHARED_SHADER_ARCHIVES + (
        'bd~bd00.nx.bea', 'bd~bd04.nx.bea', 'chara~pc07.nx.bea', 'chara~pc03.nx.bea',
        'chara~npc003.nx.bea', 'chara~pc50.nx.bea', 'chara~pc58.nx.bea', 'chara~npc001.nx.bea',
        'chara~npc053.nx.bea', 'chara~npc020.nx.bea',
    ),
    'wiggler': VULKAN_SHARED_SHADER_ARCHIVES + (
        'bd~bd00.nx.bea', 'bd~bd07.nx.bea', 'chara~pc01.nx.bea', 'chara~pc02.nx.bea',
        'chara~pc53.nx.bea', 'chara~pc54.nx.bea', 'chara~npc001.nx.bea', 'chara~npc003.nx.bea',
        'chara~npc005.nx.bea', 'chara~npc029.nx.bea', 'chara~npc051.nx.bea',
        'object~obj06_star.nx.bea', 'mg~mgResult.nx.bea',
    ),
}
VULKAN_PREVIEW_ARCHIVES = tuple(dict.fromkeys(
    archive for profile in VULKAN_SHADER_PROFILES.values() for archive in profile
))
VULKAN_PREVIEW_RECEIPT = os.path.join(GAME + '_nvn', 'cache', 'vk', 'preview-setup.txt')


def known_code(sha, build_id):
    """the game version this port builds for a given exefs/main, or None"""
    return KNOWN_MAIN.get(sha or '') or KNOWN_BUILD_ID.get((build_id or '')[:40])


def nso_build_id(path):
    try:
        with open(path, 'rb') as f: h = f.read(0x60)
        return h[0x40:0x60].hex() if h[:4] == b'NSO0' else None
    except OSError: return None


def older_than_supported(version):
    try: return tuple(int(x) for x in version.split('.')[:3]) < tuple(int(x) for x in SUPPORTED.split('.'))
    except (AttributeError, ValueError): return False
# bump when what the build makes changes in a way the file hashes below don't see
BUILD_VERSION = 1


def release():
    """the release this folder is (VERSION.txt, written by make_release.ps1), or 'dev' in a source checkout. It goes in
    the build marker, so the start screen sees when an update was unzipped over a built game and runs this step again."""
    try:
        v = open(os.path.join(HERE, 'VERSION.txt'), encoding='utf-8').read().strip()
        return v or 'dev'
    except OSError: return 'dev'
PY = sys.executable


# setup.log in <data>: everything this run printed, so a failed install leaves a file to attach to a bug report (the
# setup window and RecompLauncher only show the last lines). The previous run's stays as setup.prev.log.
_setup_log = None
_last_step = None


def log_line(line):
    if _setup_log:
        try: _setup_log.write(line + '\n'); _setup_log.flush()
        except OSError: pass


def open_setup_log(data, a):
    global _setup_log
    try:
        os.makedirs(data, exist_ok=True)
        p, q = os.path.join(data, 'setup.log'), os.path.join(data, 'setup.prev.log')
        if os.path.isfile(p): os.replace(p, q)
        _setup_log = open(p, 'w', encoding='utf-8')
    except OSError: return
    import platform, datetime
    by = ('RecompLauncher ' + os.environ.get('RECOMPLAUNCHER_VERSION', '(version not given)')) if os.environ.get('RECOMPLAUNCHER') == '1' \
        else 'the start screen' if os.environ.get('OPENJAMBOREE_START_SCREEN') == '1' else 'the command line'
    log_line('OpenJamboree setup, release %s, %s' % (release(), datetime.datetime.now().strftime('%Y-%m-%d %H:%M:%S')))
    log_line('system: %s, Python %s, started by %s' % (platform.platform(), platform.python_version(), by))
    game = a.game or '(none: rebuild from the kept copy)'
    log_line('game: %s%s' % (game, ' (%d bytes)' % os.path.getsize(a.game) if a.game and os.path.isfile(a.game) else ''))


def progress(f, text):
    global _last_step
    print('progress %.3f %s' % (max(0.0, min(1.0, f)), text), flush=True)
    if text != _last_step: _last_step = text; log_line('step: ' + text)


def say(m):
    print(m, flush=True)
    log_line(m)


def fail(msg):
    say(msg)
    raise SystemExit(1)


# RecompLauncher before 0.90.0-beta.68 stops a setup step after 5 minutes ("Its setup step took too long"), and before
# beta.66 it also passes {data} unfilled. A full build takes 10 to 30 minutes, so on those versions say so at once
# instead of letting the player wait for the cut-off. They show the last line printed, so the reason goes last.
LAUNCHER_MIN = (0, 90, 0, 68)   # 0.90.0-beta.68


def launcher_version(v):
    """'0.90.0-beta.67' -> (0, 90, 0, 67); a release without -beta.N sorts after every beta of it. None if unreadable"""
    m = re.match(r'\s*(\d+)\.(\d+)\.(\d+)(?:-[A-Za-z]+\.?(\d+))?', v or '')
    if not m: return None
    return (int(m.group(1)), int(m.group(2)), int(m.group(3)), int(m.group(4)) if m.group(4) else 1 << 30)


def old_launcher(data_arg, env):
    """the launcher version to name when it is too old to finish a build, else None. The start screen's own builds
    (OPENJAMBOREE_START_SCREEN, also when RecompLauncher started the start screen) have no time limit"""
    if env.get('OPENJAMBOREE_START_SCREEN') == '1': return None
    if env.get('RECOMPLAUNCHER') != '1' and '{data}' not in (data_arg or ''): return None
    v = env.get('RECOMPLAUNCHER_VERSION', '')
    if '{data}' in (data_arg or ''): return v or 'older than 0.90.0-beta.66'
    have = launcher_version(v)
    return v if have and have < LAUNCHER_MIN else None


def check_launcher(data_arg, full_build):
    v = old_launcher(data_arg, os.environ)
    # beta.64-65 put everything in a folder literally named {data}: never start there. beta.66-67 can still finish a
    # step that needs no recompile (Already built, a new runtime), so only a full build is refused
    if v and ('{data}' in (data_arg or '') or full_build):
        fail('This RecompLauncher (%s) is too old to set up OpenJamboree: it stops setup after 5 minutes, and building '
             'the game takes 10 to 30. Update RecompLauncher to 0.90.0-beta.68 or newer, then press Set Up again.' % v)


def nacp_version(root):
    """the version the game shows (control.nacp beside exefs/ and romfs/, or in control/ as hand-made dumps keep it),
    or None"""
    for c in (os.path.join(root, 'control.nacp'), os.path.join(root, 'control', 'control.nacp')):
        try:
            with open(c, 'rb') as f:
                f.seek(0x3060); v = f.read(0x10).split(bytes(1))[0].decode('utf-8', 'replace').strip()
            if v: return v
        except OSError: pass
    return None


def unsupported(code, version, had_update=False, folder=False):
    """the reason a copy's code is refused, with what to do about it"""
    if version and older_than_supported(version) and folder:
        # an update can't be added to an unpacked folder: setup applies it while unpacking a package
        why = ('A folder can\'t take an update: pick your game\'s .nsp or .xci instead, and add the game\'s %s update '
               '(start screen: Game files, "Add the %s update"; RecompLauncher: the update row), or unpack the game '
               'again with the %s update applied, and set up again.' % (SUPPORTED, SUPPORTED, SUPPORTED))
    elif version and older_than_supported(version):
        why = ('Add the game\'s %s update, dumped from your Switch: pick it as the update file (start screen: Game '
               'files, "Add the %s update"; RecompLauncher: the update row), or use a file that has it inside, and set up '
               'again.' % (SUPPORTED, SUPPORTED))
        if had_update: why = 'The update you added isn\'t %s. ' % SUPPORTED + why
    elif version == SUPPORTED:
        why = ('It says it is version %s but its code is different, so it may be modified or damaged: dump it again from '
               'your Switch.' % version)
    else:
        why = ('Other versions are not supported yet. If yours has a newer update in it (2.x), dump the base game and the '
               '%s update instead.' % SUPPORTED)
    return ('Your copy is version %s of the game (code %s); OpenJamboree needs %s. %s'
            % (version or '(unknown)', (code or '?')[:16], SUPPORTED, why))


def recomp_progress(line):
    """switchrecomp.py's counters: C generation is the first 15% of its time, compiling the rest"""
    m = re.match(r'\s*C generated: (\d+)/(\d+)', line)
    if m: return 0.15 * int(m.group(1)) / int(m.group(2)), 'Translating the game code to C'
    m = re.match(r'\s*compiled (\d+)/(\d+)', line)
    if m: return 0.15 + 0.85 * int(m.group(1)) / int(m.group(2)), 'Compiling the game code (%s of %s)' % (m.group(1), m.group(2))
    return None


def run(args, what, scale=None, parse=None, *, creationflags=0):
    """runs a step; with scale=(start, end), its own progress lines (or what parse(line) reads from its output) are
    passed on mapped into that range"""
    p = subprocess.Popen(args, cwd=HERE, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True,
                         encoding='utf-8', errors='replace', bufsize=1, creationflags=creationflags)
    tail = []
    for line in p.stdout:
        line = line.rstrip('\r\n')
        if scale and line.startswith('progress '):
            parts = line.split(' ', 2)
            try: progress(scale[0] + (scale[1] - scale[0]) * float(parts[1]), parts[2] if len(parts) > 2 else what)
            except ValueError: say(line)
            continue
        if scale and parse:
            r = parse(line)
            if r: progress(scale[0] + (scale[1] - scale[0]) * r[0], r[1])
        say(line)
        tail = (tail + [line])[-3:]
    p.wait()
    if p.returncode:
        last = next((t for t in reversed(tail) if t.strip()), '')
        fail('%s failed (exit %d). %s' % (what, p.returncode, last))


def write_marker(marker, data):
    tmp = marker + '.tmp'
    with open(tmp, 'w', encoding='utf-8') as f: json.dump(data, f, indent=1)
    os.replace(tmp, marker)


def sha256(path):
    h = hashlib.sha256()
    with open(path, 'rb') as f:
        for b in iter(lambda: f.read(1 << 20), b''): h.update(b)
    return h.hexdigest()


def tree_key(paths):
    """what the game code is made from on our side: the recompiler and the runtime headers it includes"""
    h = hashlib.sha256()
    for p in sorted(paths, key=os.path.basename):   # by name only, so moving a folder doesn't rebuild the game
        h.update(os.path.basename(p).encode()); h.update(sha256(p).encode())
    return h.hexdigest()


def setup_tool():
    own = os.environ.get('OPENJAMBOREE_SETUP')   # set when OpenJamboree.exe started this build
    if own and os.path.isfile(own): return own
    names = ('OpenJamboree.exe',) if WIN else ('OpenJamboree',)
    for n in names:
        for d in (HERE,):
            p = os.path.join(d, n)
            if os.path.isfile(p): return p
    fail('OpenJamboree.exe is missing from this folder: use a release package, or run launcher/build_launcher.ps1 (.NET 10 SDK).')


def compiler():
    """GCC for this system, fetched once into gcc/ (hash-checked) when there is none"""
    sys.path.insert(0, os.path.join(HERE, 'tools'))
    import get_deps
    if not os.path.isfile(get_deps.CC):
        run([PY, '-u', '-I', os.path.join(HERE, 'tools', 'get_deps.py'), 'gcc'], 'Getting the compiler')
    if not os.path.isfile(get_deps.CC): fail('The compiler could not be set up. Check the internet connection and try again.')
    return get_deps.CC


def gamepads():
    """Windows: SDL3 for PlayStation and Switch pads (deps/lib/SDL3.dll, hash-checked); XInput works without it"""
    if not WIN: return
    if not os.path.isfile(os.path.join(DEPS, 'lib', 'SDL3.dll')):
        subprocess.run([PY, '-u', '-I', os.path.join(HERE, 'tools', 'get_deps.py'), 'sdl3'], cwd=HERE)


def read_pipeline_seed(source, limit):
    with open(source, 'rb') as stream:
        data = stream.read(limit + 1)
    if len(data) > limit:
        raise ValueError('pipeline histories exceed 16 MiB')
    profile, separator, records = data.partition(b'\n')
    profile = profile.removesuffix(b'\r')
    match = re.fullmatch(rb'# OpenJamboree pipelines v1 [0-9a-f]{4,8}-[0-9a-f]{4,8}-[0-9a-f]{3} ([1-9][0-9]{0,3})', profile)
    if not separator or not match:
        raise ValueError('select a versioned pipeline history recorded by this renderer')
    key_length = int(match[1]) * 2
    desc = re.compile(rb'[0-9a-f]{16}(?:/v[0-9a-f]{1,8}:[012]{0,32})?(?:/f[0-9]{1,3})?(?:/t[1-9a-f][0-9a-f]{0,15})?')
    entries = []
    for line in records.split(b'\n'):
        record = line.removesuffix(b'\r')
        fields = record.split(b'\t')
        if fields[0] == b'C' and len(fields) == 2 and re.fullmatch(rb'[0-9a-f]{16}', fields[1]):
            entries.append(record)
        elif (fields[0] == b'G' and len(fields) == 7 and len(record) < 2047
              and (fields[1] != b'-' or fields[5] != b'-')
              and all(item == b'-' or desc.fullmatch(item) for item in fields[1:6])
              and len(fields[6]) <= key_length and len(fields[6]) % 2 == 0
              and re.fullmatch(rb'[0-9a-f]*', fields[6])):
            entries.append(record)
        elif record:
            raise ValueError('invalid pipeline history row')
    if not entries:
        raise ValueError('pipeline history is empty')
    return profile, entries, len(data)


def install_pipeline_seed(sources, games):
    """Stage compatible local histories in priority order, with each pipeline listed once."""
    remaining = 16 << 20
    profile = None
    entries = {}
    for source in sources:
        header, records, size = read_pipeline_seed(source, remaining)
        if profile is not None and header != profile:
            raise ValueError('pipeline histories have different renderer profiles')
        profile = header
        remaining -= size
        entries.update(dict.fromkeys(records))
    folder = os.path.join(games, GAME + '_nvn', 'vk')
    os.makedirs(folder, exist_ok=True)
    pending = None
    try:
        with tempfile.NamedTemporaryFile(dir=folder, prefix='pipelines-', suffix='.tmp', delete=False) as stream:
            pending = stream.name
            stream.write(b'\n'.join([profile, *entries]) + b'\n')
        os.replace(pending, os.path.join(folder, 'pipelines-setup.tsv'))
    finally:
        if pending and os.path.exists(pending):
            os.unlink(pending)
    say(f'Prepared a local seed list with {len(entries)} Vulkan pipelines.')


def prepare_vulkan_shaders(root, games, archives, scale):
    script = os.path.join(HERE, 'tools', 'nxshader', 'nxs_archive.py')
    if not os.path.isfile(script):
        fail('Preparing Vulkan shaders requires the Vulkan preview tools.')
    args = [PY, '-I', script, '--romfs', os.path.join(root, 'romfs'),
            '--cache', os.path.join(games, GAME + '_nvn', 'cache')]
    for archive in archives:
        args.extend(('--archive', archive))
    run(args, 'Preparing Vulkan shaders', scale=scale)


def prepare_vulkan_preview(data, games, build, *, finish=1.0):
    root = build.get('source', {}).get('folder') or os.path.join(data, 'dump')
    if not os.path.isfile(os.path.join(root, 'exefs', 'main')) or not os.path.isdir(os.path.join(root, 'romfs')):
        fail('Game files are missing. Set up the game again from your copy.')
    receipt = os.path.join(games, VULKAN_PREVIEW_RECEIPT)
    vk = os.path.dirname(receipt)
    chain_file = os.path.join(vk, 'CHAIN')
    version = release()
    try:
        with open(chain_file, encoding='utf-8') as stream:
            chain = stream.read().strip()
        with open(receipt, encoding='utf-8') as stream:
            if chain and stream.read().splitlines() == [version, chain]:
                progress(finish, 'Vulkan shaders already prepared')
                return
    except (OSError, ValueError):
        pass

    progress(0, 'Preparing Vulkan shaders for first play')
    prepare_vulkan_shaders(root, games, VULKAN_PREVIEW_ARCHIVES, (0.01, finish - 0.01))
    with open(chain_file, encoding='utf-8') as stream:
        chain = stream.read().strip()
    if not chain:
        fail('The Vulkan shader cache could not be verified.')
    temp = None
    try:
        with tempfile.NamedTemporaryFile(mode='w', encoding='utf-8', dir=vk, delete=False) as stream:
            temp = stream.name
            stream.write(f'{version}\n{chain}\n')
        os.replace(temp, receipt)
    finally:
        if temp and os.path.exists(temp):
            os.unlink(temp)
    progress(finish, 'Vulkan shaders ready')


def finish_pipeline_setup(games, seed, compile_cache):
    if seed:
        try:
            install_pipeline_seed(seed, games)
        except (OSError, ValueError) as error:
            fail(f'Preparing Vulkan pipelines failed. {error}')
    if compile_cache:
        history = os.path.join(games, GAME + '_nvn', 'vk', 'pipelines-setup.tsv')
        if not os.path.isfile(history):
            fail('Select a local history with --prewarm-vulkan-pipelines before compiling the cache.')
        progress(0.995, 'Compiling Vulkan pipelines for this GPU')
        run([os.path.join(games, GAME + '.exe'), '--prepare-vulkan-pipeline-cache'],
            'Compiling Vulkan pipelines', creationflags=subprocess.CREATE_NO_WINDOW)


def finish_setup(root, games, vulkan_archives, texture_archives, status, pipeline_seed=None, compile_cache=False):
    if vulkan_archives:
        prepare_vulkan_shaders(root, games, vulkan_archives, (0.97, 0.982 if texture_archives else 0.995))
    if texture_archives:
        script = os.path.join(HERE, 'tools', 'nxshader', 'nxs_texture_cache.py')
        if not os.path.isfile(script):
            fail('Preparing Vulkan textures requires the experimental Vulkan development tools.')
        args = [PY, '-I', script, '--romfs', os.path.join(root, 'romfs'),
                '--cache', os.path.join(games, 'astc_cache')]
        for archive in texture_archives:
            args.extend(('--archive', archive))
        run(args, 'Preparing Vulkan textures', scale=(0.982, 0.995))
    finish_pipeline_setup(games, pipeline_seed, compile_cache)
    progress(1.0, status)


def main():
    ap = argparse.ArgumentParser(description='Builds OpenJamboree from your own copy of the game.')
    ap.add_argument('--game', help='the game: a .nsp or .xci, or a folder with exefs/ and romfs/')
    ap.add_argument('--keys', help='prod.keys (needed for a .nsp or .xci)')
    ap.add_argument('--title-keys', help='title.keys (only if the package has no ticket; next to prod.keys is found by itself)')
    ap.add_argument('--update', help='the game\'s %s update (.nsp), for a base game older than %s' % (SUPPORTED, SUPPORTED))
    ap.add_argument('--data', default=os.environ.get('RECOMPLAUNCHER_DATA') or os.path.join(HERE, 'recompdata'))
    ap.add_argument('--prepare-vulkan-preview', action='store_true',
                    help='prepare the Vulkan preview shaders for an already built game')
    ap.add_argument('--prewarm-vulkan', metavar='ARCHIVE', action='append',
                    help='prepare Vulkan shaders from this local RomFS archive (repeat for more archives)')
    ap.add_argument('--prewarm-vulkan-profile', choices=VULKAN_SHADER_PROFILES,
                    help='prepare Vulkan shaders for an experimental gameplay route')
    ap.add_argument('--prewarm-vulkan-textures', metavar='ARCHIVE', action='append',
                    help='prepare Vulkan textures from this local RomFS archive (repeat for more archives)')
    ap.add_argument('--prewarm-vulkan-pipelines', metavar='HISTORY', action='append',
                    help='install local versioned pipeline histories, in priority order if repeated')
    ap.add_argument('--compile-vulkan-pipelines', action='store_true',
                    help='compile the staged pipeline history locally before leaving Windows preview setup')
    a = ap.parse_args()
    if a.compile_vulkan_pipelines and not WIN:
        ap.error('--compile-vulkan-pipelines requires the Windows Vulkan preview runtime')
    profile_archives = VULKAN_SHADER_PROFILES.get(a.prewarm_vulkan_profile, ())
    vulkan_archives = tuple(dict.fromkeys(profile_archives + tuple(a.prewarm_vulkan or ())))
    if not a.prepare_vulkan_preview:
        check_launcher(a.data, False)

    data = os.path.abspath(a.data)
    open_setup_log(data, a)
    dump = os.path.join(data, 'dump')
    games = os.path.join(data, 'game')
    marker = os.path.join(games, 'openjamboree_build.json')
    exe = os.path.join(games, GAME + ('.exe' if WIN else ''))
    module = os.path.join(games, GAME + ('_code.dll' if WIN else '_code.so'))
    runtime = os.path.join(RECOMPILER, 'bin', 'runtime_win64_win32.exe' if WIN else 'runtime_linux_x11')
    old = {}
    if os.path.isfile(marker):
        try: old = json.load(open(marker, encoding='utf-8'))
        except ValueError: old = {}
    if a.prepare_vulkan_preview:
        if not old or not os.path.isfile(exe) or not os.path.isfile(module):
            fail('Set up the game before preparing Vulkan shaders.')
        more_work = a.prewarm_vulkan_pipelines or a.compile_vulkan_pipelines
        prepare_vulkan_preview(data, games, old, finish=0.99 if more_work else 1.0)
        if more_work:
            finish_pipeline_setup(games, a.prewarm_vulkan_pipelines, a.compile_vulkan_pipelines)
            progress(1.0, 'Vulkan graphics ready')
        return

    # 0) the copy: a folder is used where it is; a package is checked with the keys, in seconds
    progress(0.01, 'Checking your copy of the game')
    folder = None
    if a.game and os.path.isdir(a.game):
        folder = os.path.abspath(a.game)
        if os.path.isfile(os.path.join(folder, 'exefs', 'main')): pass
        elif os.path.isfile(os.path.join(folder, 'main')) and os.path.isdir(os.path.join(os.path.dirname(folder), 'romfs')):
            folder = os.path.dirname(folder)   # the exefs folder itself was picked
        else: fail('That folder has no exefs/main. Pick the folder that holds exefs/ and romfs/, or the game .nsp/.xci file.')
        if not os.path.isdir(os.path.join(folder, 'romfs')): fail('That folder has exefs/ but no romfs/: the game data is missing.')
        source = {'folder': folder}
    elif a.game:
        if not os.path.isfile(a.game): fail('Your game file is missing: %s' % a.game)
        if not a.keys: fail('A .nsp or .xci needs your prod.keys too. Pick prod.keys, dumped from your own Switch.')
        if not os.path.isfile(a.keys): fail('Your prod.keys file is missing: %s' % a.keys)
        source = {'package': [os.path.basename(a.game), os.path.getsize(a.game), int(os.path.getmtime(a.game))]}
        if a.update:
            if not os.path.isfile(a.update): fail('Your update file is missing: %s' % a.update)
            source['update'] = [os.path.basename(a.update), os.path.getsize(a.update), int(os.path.getmtime(a.update))]
    elif os.path.isfile(os.path.join(dump, 'exefs', 'main')) or old.get('source', {}).get('folder'):
        source = old.get('source') or {'kept': True}   # rebuild from what the last setup kept (keeps_copy)
        if source.get('folder'):
            folder = source['folder']
            if not os.path.isfile(os.path.join(folder, 'exefs', 'main')): fail('The game folder used last time is gone: %s. Pick your game again.' % folder)
    else:
        fail('Pick your game: the .nsp or .xci file (with prod.keys), or a folder with exefs/ and romfs/.')

    tool = None
    unpack = ['--base-only']   # what extract applies: the base game alone, or a given update
    packages = [a.game] + ([a.update] if a.update and not folder else [])
    if a.update and folder:
        say('Note: the update file is not used with a folder (an update is applied while unpacking a .nsp/.xci).')
    if a.game and not folder:
        tool = setup_tool()
        args = [tool, 'info', '--keys=' + a.keys] + (['--title-keys=' + a.title_keys] if a.title_keys else []) + packages
        p = subprocess.run(args, capture_output=True, text=True, encoding='utf-8', errors='replace')
        if p.returncode: fail((p.stdout + p.stderr).strip().splitlines()[-1] if (p.stdout + p.stderr).strip() else 'Your game file could not be read.')
        metas = [l.split() for l in p.stdout.splitlines() if l.startswith('meta ')]
        apps = [m for m in metas if m[3] == 'Application']
        if not any(m[1] == TITLE for m in apps):
            other = ', '.join(m[1] for m in apps) or 'no game'
            fail('That file is another game (%s). Pick Super Mario Party Jamboree (%s).' % (other, TITLE))
        say('Copy checked: %s' % ', '.join('%s v%s %s' % (m[1], m[2], m[3]) for m in metas))
        # the code of the base game and of each update, read from the packages: pick what to build from now, and refuse
        # an unsupported copy before unpacking 5 GB
        lines = p.stdout.splitlines()
        disp = {(l.split()[1], l.split()[2]): l.split(None, 3)[3] for l in lines if l.startswith('version ') and len(l.split()) >= 4}
        codes = {(l.split()[1], l.split()[2]): l.split()[3:5] for l in lines if l.startswith('code ') and len(l.split()) >= 5}
        app = next(m for m in apps if m[1] == TITLE)
        patch_id = '%016x' % (int(TITLE, 16) | 0x800)
        patches = sorted((m for m in metas if m[3] == 'Patch' and m[1] == patch_id), key=lambda m: int(m[2]))
        ver = disp.get((TITLE, app[2]))
        if ver: say('Game version: %s' % ver)
        base_code = codes.get((TITLE, app[2]))
        if base_code and known_code(*base_code):
            if patches: say('Note: the update in your files is not used: your base game already has the %s code.' % SUPPORTED)
        elif base_code:
            good = [m for m in patches if codes.get((patch_id, m[2])) and known_code(*codes[(patch_id, m[2])])]
            if not good:
                if not patches: fail(unsupported(base_code[0], ver))
                upd = ', '.join(disp.get((patch_id, m[2])) or 'v' + m[2] for m in patches)
                fail('Your game is version %s and the update in your files is %s; OpenJamboree needs the %s code. Add the '
                     "game's %s update itself (not a newer one), dumped from your Switch, and set up again."
                     % (ver or '(unknown)', upd, SUPPORTED, SUPPORTED))
            use = good[-1]
            unpack = ['--patch-version=' + use[2]]
            say('Game version: %s with the %s update (v%s): building from the base game and that update.'
                % (ver or '?', disp.get((patch_id, use[2])) or SUPPORTED, use[2]))

    root = folder or dump
    main_bin = os.path.join(root, 'exefs', 'main')
    code_key = tree_key([os.path.join(RECOMPILER, f) for f in ('switchrecomp.py', 'codegen.py', 'a64.py', 'nxloader.py')]
                        + [os.path.join(HERE, 'runtime', f) for f in os.listdir(os.path.join(HERE, 'runtime')) if f.endswith('.h')])
    if not os.path.isfile(runtime): fail('The game runtime is missing (%s): use a release package.' % os.path.relpath(runtime, HERE))
    rt_hash = sha256(runtime)

    same_copy = old.get('source') == source and os.path.isfile(main_bin)
    if same_copy and old.get('code') == code_key and old.get('build') == BUILD_VERSION and os.path.isfile(module):
        if old.get('runtime') == rt_hash and os.path.isfile(exe):
            if old.get('release') != release():
                old['release'] = release(); write_marker(marker, old)
            finish_setup(root, games, vulkan_archives, a.prewarm_vulkan_textures,
                         'Already built', a.prewarm_vulkan_pipelines, a.compile_vulkan_pipelines)
            return
        # only the runtime is new (a release that changed nothing in the game code): put it in, no recompile
        shutil.copy2(runtime, exe)
        old['runtime'] = rt_hash
        old['release'] = release()
        write_marker(marker, old)
        finish_setup(root, games, vulkan_archives, a.prewarm_vulkan_textures,
                     'Updated the game runtime', a.prewarm_vulkan_pipelines, a.compile_vulkan_pipelines)
        return
    check_launcher(a.data, True)
    try: os.remove(os.path.join(games, VULKAN_PREVIEW_RECEIPT))
    except FileNotFoundError: pass
    if os.path.isfile(marker): os.remove(marker)   # a build cut short must never look finished

    # 1) compiler (once) and, on Windows, SDL3 for PlayStation/Switch pads
    progress(0.03, 'Getting the compiler (once, about 100 MB)')
    cc = compiler()
    gamepads()

    # 2) unpack a .nsp/.xci (skipped when the same file was already unpacked)
    if tool and not same_copy:
        progress(0.06, 'Unpacking your game (about 5.3 GB)')
        if os.path.isdir(dump): shutil.rmtree(dump)
        os.makedirs(data, exist_ok=True)
        run([tool, 'extract', '--keys=' + a.keys] + (['--title-keys=' + a.title_keys] if a.title_keys else [])
            + ['--title=' + TITLE] + unpack + ['--out=' + dump] + packages, 'Unpacking the game', scale=(0.06, 0.30))
    if not os.path.isfile(main_bin): fail('The game code (exefs/main) is missing after unpacking. Pick your game again.')

    # 3) the code is the one this port knows
    h = sha256(main_bin)
    ver = known_code(h, nso_build_id(main_bin))
    if not ver:
        fail(unsupported(h, nacp_version(root), folder=bool(folder)))
    say('Game code: %s' % ver)

    # 4) recompile (GCC: the first build takes 10 to 30 minutes; the C it writes is kept for later builds)
    progress(0.32, 'Recompiling the game code (10 to 30 minutes the first time)')
    os.makedirs(games, exist_ok=True)
    run([PY, '-u', '-I', os.path.join(RECOMPILER, 'switchrecomp.py'), root, '--link', '-o', GAME, '--outdir', games,
         '--cc', cc, '--runtime', runtime], 'Recompiling the game', scale=(0.32, 0.97), parse=recomp_progress)
    for f in (exe, module):
        if not os.path.isfile(f): fail('The build left no %s.' % os.path.basename(f))
    if WIN and os.path.isfile(os.path.join(DEPS, 'lib', 'SDL3.dll')):
        shutil.copy2(os.path.join(DEPS, 'lib', 'SDL3.dll'), os.path.join(games, 'SDL3.dll'))

    write_marker(marker, {'source': source, 'main_sha256': h, 'version': ver, 'code': code_key, 'runtime': rt_hash,
                          'build': BUILD_VERSION, 'release': release()})
    finish_setup(root, games, vulkan_archives, a.prewarm_vulkan_textures,
                 'Ready', a.prewarm_vulkan_pipelines, a.compile_vulkan_pipelines)


if __name__ == '__main__':
    try:
        main()
    except SystemExit:
        raise
    except BaseException as e:
        # an error nobody planned for: the whole traceback goes to setup.log, the reason to the player (last line)
        import traceback
        for line in traceback.format_exc().splitlines(): log_line(line)
        print(traceback.format_exc(), file=sys.stderr, flush=True)
        fail('Setup stopped on an unexpected error (%s: %s). Please report it with setup.log from the recompdata folder.'
             % (type(e).__name__, e))
