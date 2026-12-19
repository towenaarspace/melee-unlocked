"""YouGame Ranked from the online menu, end to end on this PC, hidden: two launcher bridges (the real
bridge code, port_launcher_yougame_test --serve) signed in to the local stand-in site
(fake_site.py), two Source Port games whose menus pick the first YouGame row (online_bot.txt), the
stand-in room pairing them, and the match played over the games' own UDP.

    py -3.12 tools/yougame_fake/e2e.py --out run-source/yg-e2e [--frames 4200]

Pass: both games signed in through their bridge, the stand-in issued two tickets carrying the build's
hashes, both games exchanged addresses in the room and played online frames with zero checksum
mismatches. Nothing reaches YouGame or Slippi.
SPDX-License-Identifier: GPL-2.0-or-later
"""
import argparse
import json
import os
import re
import subprocess
import sys
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
REL = Path(os.environ.get('YG_E2E_BIN', str(ROOT / 'build-avx2' / 'port' / 'Release')))


def find_iso():
    sys.path.insert(0, str(ROOT / 'tools'))
    from melee_iso import find_iso as f   # noqa: E402
    return f()


def main():
    ap = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    ap.add_argument('--out', default='run-source/yg-e2e')
    ap.add_argument('--frames', type=int, default=4200)
    ap.add_argument('--script', default='port/scripts/online_bot.txt')
    ap.add_argument('--timeout', type=int, default=0)
    ap.add_argument('--older', default='', help='YouGame allows only this release: one game, expect the offer and the restart')
    ap.add_argument('--capture', type=int, default=0, help='a picture every N presented frames in each game folder (shots/)')
    ap.add_argument('--friends', action='store_true', help='Friends: each game types the code of the other player')
    ap.add_argument('--quick-chat', action='store_true',
                    help="each game signed in to its own test Slippi account with its own 16 quick chat messages: "
                         "each game must use the other player's messages for the other port (Slippi's matchmaking does)")
    ap.add_argument('--main-stage', action='store_true', help='enable the optional Main Stage UI on seat 1')
    a = ap.parse_args()
    if a.friends:
        a.script = 'port/scripts/yougame_friends_bot.txt'
    if a.older:
        a.script = 'port/scripts/yougame_older_bot.txt'
    out = (ROOT / a.out).resolve()
    out.mkdir(parents=True, exist_ok=True)
    iso = os.environ.get('MELEE_ISO') or find_iso()
    if not iso:
        sys.exit('no ISO (MELEE_ISO)')
    no_window = 0x08000000
    portfile = out / 'fake.port'
    portfile.unlink(missing_ok=True)
    fake_log = out / 'fake.jsonl'
    fake_log.unlink(missing_ok=True)
    fake = subprocess.Popen([sys.executable, '-I', str(ROOT / 'tools/yougame_fake/fake_site.py'), '--log', str(fake_log),
                             '--portfile', str(portfile)] + (['--allowed', f'{a.older}:{"a" * 64}:{"b" * 64}'] if a.older else []),
                            creationflags=no_window)
    for _ in range(100):
        if portfile.exists() and portfile.read_text():
            break
        time.sleep(0.05)
    site = f'http://127.0.0.1:{portfile.read_text()}'
    version = (ROOT / 'VERSION').read_text().strip()
    # YG_E2E_EXE: another game exe in REL (melee_port.exe: the Static Recomp); YG_E2E_EXTRA: more game arguments (a mod disc).
    exe, dll = REL / os.environ.get('YG_E2E_EXE', 'melee_source.exe'), REL / 'melee_game.dll'
    bridges, games, results = [], [], {'site': site}
    try:
        lines = []
        # YG_E2E_FAKE_BRIDGE=1: fake_bridge.py stands in for the launcher's bridge (the test program has only --serve-web).
        if os.environ.get('YG_E2E_FAKE_BRIDGE') == '1':
            fb = subprocess.Popen([sys.executable, '-I', str(ROOT / 'tools/yougame_fake/fake_bridge.py'), '--site', site,
                                   '--players', '1' if a.older else '2'],
                                  stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True, creationflags=no_window)
            bridges.append(fb)
            while len(lines) < (1 if a.older else 2):
                line = fb.stdout.readline().split()
                if not line:
                    sys.exit('fake bridge ended')
                if line[0] == 'BRIDGE':
                    results[f'bridge{len(lines)}'] = {'url': line[1], 'name': line[3], 'code': line[4]}
                    lines.append(line)
        for i, email in enumerate(('alice@example.test', 'bob@example.test')[:0 if lines else 1 if a.older else 2]):
            b = subprocess.Popen([str(REL / 'port_launcher_yougame_test.exe'), '--serve', site, email, 'pw', version, str(exe), str(dll)],
                                 stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True, creationflags=no_window)
            line = b.stdout.readline().split()
            if not line or line[0] != 'BRIDGE':
                sys.exit(f'bridge {i} failed: {" ".join(line)}')
            bridges.append(b)
            lines.append(line)
            results[f'bridge{i}'] = {'url': line[1], 'name': line[3], 'code': line[4]}
        for i, line in enumerate(lines):
            d = out / f'p{i + 1}'
            (d / 'user').mkdir(parents=True, exist_ok=True)
            if a.quick_chat:   # a made-up account: hidden runs never reach Slippi's servers
                (d / 'user' / 'user.json').write_text(json.dumps({
                    'uid': f'qctest{i + 1}', 'playKey': f'qctestkey{i + 1}', 'displayName': f'QcTest{i + 1}',
                    'connectCode': f'QCT#{i + 1}', 'chatMessages': [f'P{i + 1} says {n}' for n in range(16)]}), encoding='utf-8')
            if a.friends:   # the code entry's suggestion is the other player's code
                # Full-width, as the game itself saves a code it played (two bytes each in its text).
                other = ''.join(chr(ord(c) + 0xFEE0) if '!' <= c <= '~' else c for c in lines[1 - i][4])
                (d / 'user' / 'direct-codes.json').write_text(json.dumps([{'connectCode': other, 'lastPlayed': ''}],
                                                                         indent=2, ensure_ascii=False), encoding='utf-8')
            (d / 'cards').mkdir(exist_ok=True)
            settings = d / 'settings.ini'
            style = 'redesigned_ui 1\nredesigned_ui_defaults 1\n' if a.main_stage and i == 0 else ''
            settings.write_text('startup 0\nbackend d3d11\nvolume 0\nscale 1\n' + style)
            env = dict(os.environ, MELEE_NO_GC_ADAPTER='1', APPDATA=str(d / 'appdata'), LOCALAPPDATA=str(d / 'localappdata'),
                       YOUGAME_BRIDGE=line[1], YOUGAME_TOKEN=line[2], MELEE_YOUGAME_LAUNCHER='1',
                       MELEE_TEST_YOUGAME_OPEN='1')   # this build ships YouGame as Coming soon: the test opens it
            env.pop('MELEE_NET_LAG_MS', None)
            # YG_E2E_ENV_P1 / _P2="NAME=value|...": one player's own settings (network lag, jitter and loss, a character).
            for kv in os.environ.get(f'YG_E2E_ENV_P{i + 1}', '').split('|'):
                if '=' in kv:
                    env[kv.split('=', 1)[0]] = kv.split('=', 1)[1]
            # YG_E2E_SCRIPT_P1 / _P2: one player's own script (a Static Recomp boots through its title screens).
            # YG_E2E_EXE_P2: the second player's engine (mixed Source Port and Static Recomp pairs).
            exe_i = REL / os.environ['YG_E2E_EXE_P2'] if i == 1 and os.environ.get('YG_E2E_EXE_P2') else exe
            cmd = [str(exe_i), '--iso', str(iso), '--hidden', '--volume', '0', '--frames', str(a.frames),
                   '--script', str((ROOT / os.environ.get(f'YG_E2E_SCRIPT_P{i + 1}', a.script)).resolve()), '--sys-dir', str(ROOT / 'port' / 'slippi_sys'),
                   '--user-dir', str(d / 'user'), '--card-dir', str(d / 'cards'), '--settings-path', str(settings),
                   '--load-settings', '--log-file', str(d / 'port.log'), '--replay-dir', str(d), '--time-base', '1',
                   '--allow-matchmaking'] + [x for x in os.environ.get('YG_E2E_EXTRA', '').split('|') if x]
            if a.main_stage:
                cmd.append('--pc-settings')
            if a.capture:
                (d / 'shots').mkdir(exist_ok=True)
                cmd += ['--window', '1440x1080', '--capture', str(d / 'shots' / 'f.ppm'), '--capture-every', str(a.capture)]
            log = open(d / 'log.txt', 'w')
            games.append((subprocess.Popen(cmd, cwd=ROOT, stdout=log, stderr=subprocess.STDOUT, env=env, creationflags=no_window), log))
            time.sleep(1.0)
        deadline = time.time() + (a.timeout or a.frames / 40 + 90)
        for p, log in games:
            try:
                p.wait(timeout=max(1, deadline - time.time()))
            except subprocess.TimeoutExpired:
                p.kill()
            log.close()
    finally:
        bridge_out = []
        for b in bridges:
            try:
                b.stdin.close()
                bridge_out.append(b.stdout.read())
                b.wait(timeout=5)
            except Exception:
                b.kill()
        fake.kill()

    if a.older:
        text = (out / 'p1' / 'port.log').read_text(errors='replace') if (out / 'p1' / 'port.log').exists() else ''
        restart = [l for l in ''.join(bridge_out).splitlines() if l.startswith('RESTART')]
        row = {'signed_in': bool(re.search(r'yougame: signed in as', text)),
               'searched_slippi': 'mm.slippi.gg' in text,
               'game_asked_restart': 'restarting in the release YouGame is on' in text,
               'launcher_got': restart[0] if restart else None,
               'ticket_requests': sum(1 for l in fake_log.read_text().splitlines() if '"route": "ticket"' in l) if fake_log.exists() else 0}
        ok = row['signed_in'] and row['game_asked_restart'] and row['launcher_got'] == f'RESTART {a.older} ranked' and              row['ticket_requests'] == 0 and not row['searched_slippi']
        (out / 'result.json').write_text(json.dumps(row, indent=2))
        print(('PASS' if ok else 'FAIL') + ' yougame older release: ' + json.dumps(row) + f' | evidence {out}')
        return 0 if ok else 1

    entries = [json.loads(l) for l in fake_log.read_text().splitlines() if l.strip()] if fake_log.exists() else []
    tickets = [e for e in entries if e.get('route') == 'ticket']
    cands = [e for e in entries if e.get('route') == 'room-cand']
    ok = True
    for i in range(2):
        text = (out / f'p{i + 1}' / 'port.log').read_text(errors='replace') if (out / f'p{i + 1}' / 'port.log').exists() else ''
        signed = re.search(r'yougame: signed in as (.+)', text)
        found = 'YouGame opponent found' in text
        frames = [int(m) for m in re.findall(r'online frame (\d+) wall', text)]
        cs = re.findall(r'checksums agree through frame (\d+) \((\d+) compared, (\d+) mismatched\)', text)
        # The log's counts are running totals: the last line holds the match's own.
        mism = int(cs[-1][2]) if cs else 0
        compared = int(cs[-1][1]) if cs else 0
        row = {'signed_in': signed.group(1) if signed else None, 'opponent_found': found,
               'online_frames': max(frames) if frames else 0, 'checksums_compared': compared, 'mismatched': mism,
               'slippi_servers': 'mm.slippi.gg' in text, 'stdio_or_ring': ('YouGame mode (stdio bridge' in text or 'directAttach' in text)}
        if a.quick_chat:   # 'quick chat: port N uses ...' lines (hidden test runs name the first message)
            uses = dict(re.findall(r"quick chat: port (\d) uses (.+)", text))
            row['quick_chat'] = uses
            # The ticket's ports are not known in advance: this game's own port shows its messages, the other its peer's.
            mine, theirs = f"'P{i + 1} says 0'", f"'P{2 - i} says 0'"
            ok &= sorted(v.split(' (first ')[-1].rstrip(')') for v in uses.values()) == sorted([mine, theirs])
        results[f'p{i + 1}'] = row
        ok &= bool(signed) and found and row['online_frames'] > 600 and mism == 0 and not row['slippi_servers'] and not row['stdio_or_ring']
    results['tickets'] = [{'user': t['user'], 'queue': t['body'].get('queue'), 'build': t['body'].get('build'),
                           'compat': (t['body'].get('lobby') or {}).get('compatibility'), 'cookie': t['cookie']} for t in tickets]
    results['candidates_exchanged'] = len(cands)
    ok &= len(tickets) >= 2 and all(t['body'].get('build', {}).get('exe_sha256') for t in tickets) and len(cands) >= 2
    results['pass'] = bool(ok)
    (out / 'result.json').write_text(json.dumps(results, indent=2))
    print(('PASS' if ok else 'FAIL') + ' yougame e2e: ' + json.dumps({k: results[k] for k in ('p1', 'p2')}) + f' | evidence {out}')
    return 0 if ok else 1


if __name__ == '__main__':
    sys.exit(main())
