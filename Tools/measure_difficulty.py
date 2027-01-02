"""Lets the computer fly many sorties and notes what each stage costs, to set the difficulty by.

The computer is no human: use the numbers to compare settings, and play to judge how it feels.
Without picture and with fixed time steps the game runs many times faster than real time. Results are in the log as "LEVEL":
  set SKY_SORTIES=20
  set SKY_TRY=4:GunSpread=1.0,PauseTime=2   (optional: changes the skill of the enemies of the fourth stage, for this run only; separate stages with a space)
  set SKY_FROM=6   (optional: starts every sortie at this stage, with an undamaged aircraft)
  UnrealEditor-Cmd.exe <SkyCombat.uproject> -game -nullrhi -nosound -unattended -nosplash -benchmark -fps=60 -ExecCmds="py <this file>"
"""
import os
import re
import unreal

SYSTEM = unreal.SystemLibrary
FROM = int(os.environ.get('SKY_FROM', '1'))
WANTED = int(os.environ.get('SKY_SORTIES', '20'))
LONGEST = 1200.0  # s of game time, in case the two never meet


def try_settings():
    settings = unreal.get_default_object(unreal.SkySortieSettings)
    stages = settings.get_editor_property('stages')
    for change in os.environ.get('SKY_TRY', '').split():
        number, values = change.split(':')
        stage = stages[int(number) - 1].copy()
        skill = stage.get_editor_property('skill').copy()
        if not skill.import_text('(%s)' % values):
            raise ValueError(change)
        stage.set_editor_property('skill', skill)
        stages[int(number) - 1] = stage
    settings.set_editor_property('stages', stages)
    for number, stage in enumerate(settings.get_editor_property('stages')):
        unreal.log('LEVEL setting of stage %d: %s' % (number + 1, stage.get_editor_property('skill').export_text()))


state = {'stage': None, 'before': None, 'rows': {}, 'ends': [], 'pilot': False}


def live(cls):
    return [a for a in unreal.ObjectIterator(cls) if not a.get_name().startswith('Default__') and a.get_world() and SYSTEM.is_valid(a)]


def restart(sortie):
    sortie.restart()
    for _ in range(FROM - 1):
        sortie.skip_stage()


def boss():
    """What is left of the boss."""
    found = live(unreal.SkyBoss)
    return found[0].get_report().split(' seen')[0] if found else ''


def average(values):
    return sum(values) / len(values) if values else 0.0


def finish(pawn):
    for stage, rows in sorted(state['rows'].items()):
        done = [row for row in rows if row['done']]
        unreal.log('LEVEL stage %d: entered %d, done %d | when done: %.0f s, %.1f broken, %.1f missiles, %.0f bullets, %.1f times in thick cloud | so far at its end: %.1f broken, %.1f missiles left' % (
            stage + 1, len(rows), len(done), average([r['time'] for r in done]), average([r['breaks'] for r in done]), average([r['missiles'] for r in done]),
            average([r['bullets'] for r in done]), average([r['dives'] for r in done]), average([r['breaks_total'] for r in done]), average([r['missiles_left'] for r in done])))
    unreal.log('LEVEL won %d of %d, ranks %s' % (sum(end['won'] == '1' for end in state['ends']), len(state['ends']), ' '.join(end['rank'] for end in state['ends'])))
    unreal.unregister_slate_post_tick_callback(handle)
    SYSTEM.quit_game(pawn, None, unreal.QuitPreference.QUIT, False)


def tick(delta):
    if not (live_now := live(unreal.SkySortie)):
        return
    sortie, pawn = live_now[0], live(unreal.SkyFlightPawn)[0]
    if not state['pilot']:
        SYSTEM.execute_console_command(pawn, 'sky.Autopilot 1')
        state['pilot'] = True
        try:
            try_settings()
        except Exception as error:
            # Otherwise it would measure the wrong thing.
            unreal.log_error('LEVEL could not change the settings: %r' % error)
            unreal.unregister_slate_post_tick_callback(handle)
            SYSTEM.quit_game(pawn, None, unreal.QuitPreference.QUIT, False)
            return
        restart(sortie)
        return
    report = dict(re.findall(r'(\w+)=(\S+)', sortie.get_report()))
    now = {'time': float(report['time']), 'breaks': pawn.get_breaks(), 'missiles': pawn.get_missiles_left(), 'bullets': pawn.get_bullets_left()}
    stage = int(report['stage']) if report['state'] == 'running' else None

    if stage is not None and pawn.is_in_cloud() and not state.get('in_cloud'):
        state['dives'] = state.get('dives', 0) + 1
    state['in_cloud'] = pawn.is_in_cloud()

    if stage != state['stage']:
        before = state['before']
        if before is not None:
            state['rows'].setdefault(state['stage'], []).append({
                'done': report['won'] == '1' or (stage is not None and stage > state['stage']),
                'time': now['time'] - before['time'], 'breaks': now['breaks'] - before['breaks'],
                'missiles': before['missiles'] - now['missiles'], 'bullets': before['bullets'] - now['bullets'],
                'dives': state.get('dives', 0), 'breaks_total': now['breaks'], 'missiles_left': now['missiles']})
        state.update(stage=stage, before=now if stage is not None else None, dives=0)

    stuck = report['state'] == 'running' and now['time'] > LONGEST
    if report['state'] == 'result' or stuck:
        if stuck:
            unreal.log_warning('LEVEL gave up after %.0f s: %s' % (LONGEST, sortie.get_report()))
        else:
            state['ends'].append(report)
            unreal.log('LEVEL sortie %d: %s | %s' % (len(state['ends']), sortie.get_report(), boss()))
        state.update(stage=None, before=None)
        state['tries'] = state.get('tries', 0) + 1
        if state['tries'] >= WANTED:
            finish(pawn)
            return
        restart(sortie)


handle = unreal.register_slate_post_tick_callback(tick)
