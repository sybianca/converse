# SPDX-License-Identifier: AGPL-3.0-only
"""Prepare versioned references on demand, or consume them with read-only permissions."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys
import zipfile

HERE = Path('.github/environment')
WORK = Path('build/reference')
HOSTS = {
    'converse_clap_ports': ['tests/plugin/ClapPorts.cpp'],
    'converse_session_host': ['tests/plugin/SessionHost.cpp', 'engine/CMakeLists.txt',
                              'engine/ParamTable.cpp', 'engine/ParamTable.h'],
}


def run(*args, capture=False, **kwargs):
    return subprocess.run(list(map(str, args)), check=True, text=True,
                          stdout=subprocess.PIPE if capture else None, **kwargs).stdout


def fingerprint(values, paths=()):
    inputs = dict(values)
    for path in map(Path, paths):
        # The same checkout may use different line endings on Windows.
        inputs[path.as_posix()] = hashlib.sha256(path.read_bytes().replace(b'\r\n', b'\n')).hexdigest()
    return hashlib.sha256(json.dumps(inputs, sort_keys=True).encode()).hexdigest()


def unpack(archive, directory, names):
    with zipfile.ZipFile(archive) as source:
        if sorted(source.namelist()) != sorted(names):
            raise ValueError(f'Unexpected file list in {archive}')
        directory.mkdir(parents=True, exist_ok=True)
        for name in names:
            if Path(name).name != name or name in ('.', '..'):
                raise ValueError('Unsafe asset name')
            target = directory / name
            target.write_bytes(source.read(name))
            target.chmod(0o755)


def reference(kind, key, directory, names, produce, prepare):
    """Only a confirmed 404 permits publishing. Never overwrite a release."""
    tag = f"ref-{os.environ['RUNNER_OS'].lower()}-{kind}-{key}"
    repo = os.environ['GITHUB_REPOSITORY']
    archive = WORK / (kind + '.zip')
    info = subprocess.run(['gh', 'api', f'repos/{repo}/releases/tags/{tag}'],
                          capture_output=True, text=True)
    if info.returncode == 0:
        asset, = json.loads(info.stdout)['assets']
        if asset['name'] != archive.name:
            raise ValueError(f'Unexpected asset for {tag}')
        run('gh', 'release', 'download', tag, '-R', repo, '--pattern', archive.name,
            '--dir', WORK, '--clobber')
        if asset.get('digest') != 'sha256:' + hashlib.sha256(archive.read_bytes()).hexdigest():
            raise ValueError(f'Invalid GitHub asset digest for {tag}')
        unpack(archive, directory, names)
        print('Reused', tag, flush=True)
        return
    if 'HTTP 404' not in info.stderr:
        raise RuntimeError(info.stderr)
    if not prepare:
        raise RuntimeError(f'Missing {tag}. Run Environment for this platform on main first.')
    directory.mkdir(parents=True, exist_ok=True)
    produce(directory)
    with zipfile.ZipFile(archive, 'w', compression=zipfile.ZIP_DEFLATED) as out:
        for name in names:
            out.write(directory / name, name)
    run('gh', 'release', 'create', tag, archive, '-R', repo, '--target', os.environ['GITHUB_SHA'],
        '--prerelease', '--latest=false', '--title', f"CI {kind} {key[:12]} ({os.environ['RUNNER_OS']})",
        '--notes', 'Build reference for Converse CI. Source and third-party notices at the tagged commit.')


def linux_image(prepare):
    repo = 'ghcr.io/' + os.environ['GITHUB_REPOSITORY'].lower() + '-build-linux'
    key = fingerprint({'arch': 'amd64'}, [HERE / 'linux/Dockerfile'])
    run('docker', 'login', 'ghcr.io', '-u', os.environ['GITHUB_ACTOR'], '--password-stdin',
        input=os.environ['GH_TOKEN'])

    def publish(directory):
        tag = repo + ':' + key
        run('docker', 'build', '--platform', 'linux/amd64', '-t', tag, HERE / 'linux')
        run('docker', 'run', '--rm', '--user', f'{os.getuid()}:{os.getgid()}', '-e', 'HOME=/tmp',
            tag, 'bash', '-ec',
            'cmake --version; ccache --version; ninja --version; timeout -k 2 20 xvfb-run -a true')
        run('docker', 'push', tag)
        digests = json.loads(run('docker', 'image', 'inspect', '--format',
                                 '{{json .RepoDigests}}', tag, capture=True))
        digest = next(d for d in digests if d.startswith(repo + '@sha256:'))
        (directory / 'image.txt').write_text(digest)

    reference('image', key, WORK, ['image.txt'], publish, prepare)
    image = (WORK / 'image.txt').read_text()
    if not re.fullmatch(re.escape(repo) + r'@sha256:[0-9a-f]{64}', image):
        raise ValueError('Unexpected Linux image reference')
    return image


def native_tools(platform, prepare):
    directory = (WORK / 'bin').resolve()
    suffix = '.exe' if platform == 'Windows' else ''
    key = fingerprint({'platform': platform, 'arch': os.environ['RUNNER_ARCH']},
                      [HERE / 'native/prepare.py'])

    def prepare_tools(dest):
        # os.replace needs the same volume. Windows hosts use C: for temp and D: for checkout.
        env = os.environ.copy()
        env.pop('GH_TOKEN', None)
        env['TMPDIR'] = str(dest)
        run(sys.executable, HERE / 'native/prepare.py', '--output', dest, env=env)

    reference('tools', key, directory, ['ccache' + suffix, 'ninja' + suffix], prepare_tools, prepare)
    os.environ['PATH'] = str(directory) + os.pathsep + os.environ['PATH']
    run(directory / ('ccache' + suffix), '--version')
    run(directory / ('ninja' + suffix), '--version')
    return key


def host_key(target, aide_key, clap, sources):
    inputs = {'aide': aide_key, 'target': target}
    if target == 'converse_clap_ports':
        inputs['clap'] = clap
    return fingerprint(inputs, ['CMakeLists.txt', 'tests/CMakeLists.txt',
                                'cmake/ConverseWarnings.cmake', *sources])


def main(prepare):
    platform = os.environ['RUNNER_OS']
    if prepare and os.environ.get('GITHUB_REF') != 'refs/heads/main':
        raise RuntimeError('Only main can prepare reference releases')
    WORK.mkdir(parents=True, exist_ok=True)
    windows = platform == 'Windows'
    suffix = '.exe' if windows else ''
    preset = {'Windows': 'windows-release', 'Linux': 'release', 'macOS': 'macos-release'}[platform]
    build = Path('build') / preset
    prefix = []
    config = ['cmake', '--preset', preset, '-DCONVERSE_PORTABILITY_TESTS=ON']
    identity = {'platform': platform, 'arch': os.environ['RUNNER_ARCH'], 'preset': preset}
    if platform == 'Linux':
        identity['image'] = linux_image(prepare)
        # Bind just this checkout. No GitHub token or Docker socket in the build container.
        # --init: as process 1, xvfb-run never receives the signal that says Xvfb is ready, and waits forever.
        prefix = ['docker', 'run', '--rm', '--init', '--user', f'{os.getuid()}:{os.getgid()}',
                  '-v', f'{Path.cwd()}:/work', '-w', '/work', '-e', 'HOME=/tmp',
                  '-e', 'CCACHE_DIR=/work/.ccache', '-e', 'CCACHE_MAXSIZE=1G',
                  '-e', 'CCACHE_COMPILERCHECK=content', '-e', 'CMAKE_C_COMPILER_LAUNCHER=ccache',
                  '-e', 'CMAKE_CXX_COMPILER_LAUNCHER=ccache', identity['image']]
    else:
        identity['tools'] = native_tools(platform, prepare)
        identity['cmake'] = run('cmake', '--version', capture=True).splitlines()[0]
        if windows:
            identity['msvc'] = os.environ['VCToolsVersion']
            identity['sdk'] = os.environ['WindowsSDKVersion']
            config += ['-G', 'Ninja', '-DCMAKE_BUILD_TYPE=Release', '-DCMAKE_C_COMPILER=cl',
                       '-DCMAKE_CXX_COMPILER=cl']
        else:
            identity['xcode'] = run('xcodebuild', '-version', capture=True)
            identity['sdk'] = run('xcrun', '--show-sdk-version', capture=True)

    def invoke(*args):
        env = os.environ.copy()
        env.pop('GH_TOKEN', None)
        run(*prefix, *args, env=env)

    identity['juce'] = run('git', '-C', 'libs/JUCE', 'rev-parse', 'HEAD', capture=True).strip()
    identity['config'] = config
    aide_key = fingerprint(identity, ['cmake/ConverseJUCE.cmake', 'CMakePresets.json'])
    aide = 'juceaide' + suffix
    hosts = WORK / 'hosts'
    invoke('ccache', '--zero-stats')

    def bootstrap(dest):
        invoke(*config, '-DCONVERSE_JUCEAIDE=', '-DCONVERSE_HOST_DIR=')
        source = Path((build / 'juceaide-path.txt').read_text().strip())
        if prefix:
            source = source.relative_to('/work')
        shutil.copy2(source, dest / aide)

    reference('juceaide', aide_key, WORK, [aide], bootstrap, prepare)

    def build_path(path):
        return '/work/' + path.as_posix() if prefix else path.resolve().as_posix()

    config += ['-DCONVERSE_JUCEAIDE:FILEPATH=' + build_path(WORK / aide)]
    clap = run('git', '-C', 'libs/clap-juce-extensions', 'rev-parse', 'HEAD', capture=True).strip()
    configured = False
    for target, sources in HOSTS.items():
        name = target + suffix
        key = host_key(target, aide_key, clap, sources)

        def build_host(dest):
            nonlocal configured
            if not configured:
                invoke(*config, '-DCONVERSE_HOST_DIR=')
                configured = True
            invoke('cmake', '--build', '--preset', preset, '--target', target)
            shutil.copy2(build / 'tests' / name, dest / name)

        reference(target, key, hosts, [name], build_host, prepare)
    if not prepare:
        invoke(*config, '-DCONVERSE_HOST_DIR:PATH=' + build_path(hosts))
        invoke('cmake', '--build', '--preset', preset, '--target', 'converse_portability')
        invoke('ccache', '--show-stats')
        cmd = ['ctest', '--preset', preset, '-L', '^portability$', '--no-tests=error']
        invoke(*(['xvfb-run', '-a'] if prefix else []), *cmd)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('mode', choices=['prepare', 'check'])
    main(parser.parse_args().mode == 'prepare')
