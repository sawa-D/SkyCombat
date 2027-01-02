"""Measures how long frames take in straight flight, inside cloud, and fighting one and two enemies and the boss. Changes nothing in the project.

Set SKY_FPS_CAP to 60 to see how evenly frames come, as when playing. Without it nothing holds the game back: that shows
the true GPU time, but the frame times are of no use, because off screen the game runs ahead of the GPU and then waits in jerks.

Run the game with it (one line; about eight minutes; the speakers stay silent because the window is not in front):
  UnrealEditor-Cmd.exe <SkyCombat.uproject> -game -RenderOffscreen -windowed -ResX=1920 -ResY=1080 -ForceRes -unattended -nosplash
      -ExecCmds="py <this file>"
Then: python Tools/summarize_performance.py
Frame times go to Saved/Profiling/CSV, what was going on in each frame to Saved/Profiling/sky_state.json.
"""
import json
import os
import random
import unreal

CAP = int(os.environ.get('SKY_FPS_CAP', '0'))
SUFFIX = '_%d' % CAP if CAP else ''
SPEED = 20000.0  # cm/s in the scripted flights
GAMEPLAY = unreal.GameplayStatics
SYSTEM = unreal.SystemLibrary

# Name, enemies, flight, seconds to settle, seconds to measure.
PHASES = [
    ('warmup', 1, 'battle', 2, 40),
    ('straight', 0, 'start', 6, 25),
    ('cloud', 0, 'cloud', 6, 25),
    ('battle1', 1, 'battle', 6, 70),
    ('battle2', 2, 'battle', 6, 100),
    ('cloud2', 2, 'cloud', 6, 25),
    ('boss', 0, 'boss', 25, 90),
]
# SKY_ONLY=boss measures only that one, after the warm-up.
if os.environ.get('SKY_ONLY'):
    PHASES = [phase for phase in PHASES if phase[0] in ('warmup', os.environ['SKY_ONLY'])]

state = {'index': -1, 'began': 0.0, 'capturing': False, 'start': None, 'path': None, 'profiled': False}
records = {}


def live(cls):
    return [a for a in unreal.ObjectIterator(cls) if not a.get_name().startswith('Default__') and a.get_world() and SYSTEM.is_valid(a)]


def console(actor, command):
    SYSTEM.execute_console_command(actor, command)


def find_cloudy_path(sky, seconds):
    """The straight level line that stays deepest inside cloud: (start, yaw)."""
    random.seed(7)
    best, found = -1.0, None
    length = SPEED * seconds
    for _ in range(4000):
        start = unreal.Vector(random.uniform(-9e5, 9e5), random.uniform(-9e5, 9e5), random.uniform(1.0e5, 3.5e5))
        yaw = random.uniform(-180.0, 180.0)
        ahead = unreal.Rotator(0.0, 0.0, yaw).get_forward_vector()
        depths = [sky.get_cloud_depth(start + ahead * (length * step / 11.0)) for step in range(12)]
        score = sum(min(depth, 120.0) for depth in depths)
        if score > best:
            best, found = score, (start, yaw)
    unreal.log('PERF cloud path, average capped depth %.0f m of 120' % (best / 12.0))
    return found


def begin(pawn, phase):
    name, enemies, flight, settle, measure = phase
    console(pawn, 'sky.Autopilot %d' % (flight in ('battle', 'boss')))
    # The sortie would bring in enemies of its own, and stop the game at its end.
    for actor in live(unreal.SkySortie) + live(unreal.SkyEnemyPawn) + live(unreal.SkyBoss):
        actor.destroy_actor()
    sky = live(unreal.SkyCloudscape)[0]
    if flight == 'cloud':
        place, yaw = find_cloudy_path(sky, settle + measure)
        state['path'] = (place, yaw)
        pawn.set_actor_location_and_rotation(place, unreal.Rotator(0.0, 0.0, yaw), False, True)
    else:
        pawn.set_actor_transform(state['start'], False, True)
    for _ in range(enemies):
        # It moves to its own starting place by itself.
        console(pawn, 'summon /Script/SkyCombat.SkyEnemyPawn')
    unreal.log('PERF phase %s, %d enemies' % (name, len(live(unreal.SkyEnemyPawn))))


def finish(pawn):
    folder = os.path.join(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_saved_dir()), 'Profiling')
    os.makedirs(folder, exist_ok=True)
    with open(os.path.join(folder, 'sky_state%s.json' % SUFFIX), 'w') as file:
        json.dump(records, file)
    unreal.log('PERF done')
    SYSTEM.quit_game(pawn, None, unreal.QuitPreference.QUIT, False)


def tick(delta):
    pawns = live(unreal.SkyFlightPawn)
    if not pawns:
        return
    pawn = pawns[0]
    now = GAMEPLAY.get_time_seconds(pawn)
    if state['index'] < 0:
        if now < 3.0:
            return
        state['start'] = pawn.get_actor_transform()
        for command in ('r.VSync 0', 't.MaxFPS %d' % CAP, 'r.ProfileGPU.ShowUI 0'):
            console(pawn, command)
        for name in ('r.ScreenPercentage', 'r.AntiAliasingMethod', 'sg.ResolutionQuality', 'sg.EffectsQuality', 'sg.ShadowQuality', 'sg.GlobalIlluminationQuality'):
            unreal.log('PERF %s = %s' % (name, SYSTEM.get_console_variable_string_value(name)))
        state.update(index=0, began=now)
        begin(pawn, PHASES[0])
        return

    phase = PHASES[state['index']]
    name, enemies, flight, settle, measure = phase
    elapsed = now - state['began']
    if pawn.is_shot_down():
        pawn.start_over()
    # Those shot down are replaced at once, or most of the time nobody would be about.
    for _ in range(enemies - len([foe for foe in live(unreal.SkyEnemyPawn) if not foe.get_editor_property('hidden')])):
        console(pawn, 'summon /Script/SkyCombat.SkyEnemyPawn')
    if flight == 'boss' and not live(unreal.SkyBoss):
        console(pawn, 'summon /Script/SkyCombat.SkyBoss')
    if flight not in ('battle', 'boss'):
        pawn.get_movement_component().set_editor_property('forward_speed', SPEED)
    # SKY_HOLES=1 drops bombs all the time, which also keeps as many holes in the clouds as there can be. Start the game with
    # -ini:Game:[/Script/SkyCombat.SkyBombSettings]:Count=500 or they run out.
    if os.environ.get('SKY_HOLES') and now - state.get('hole', -9.0) > 1.5:
        state['hole'] = now
        pawn.drop_bomb()
    if state['capturing']:
        foes = live(unreal.SkyEnemyPawn)
        place = pawn.get_actor_location()
        records[name].append([
            SYSTEM.get_frame_count(),
            round(live(unreal.SkyCloudscape)[0].get_cloud_depth(place), 1),
            len([foe for foe in foes if not foe.get_editor_property('hidden')]),
            round(min([(foe.get_actor_location() - place).length() / 100.0 for foe in foes] or [0.0])),
            round(pawn.get_velocity().length() / 100.0),
        ])
    if not state['capturing'] and settle <= elapsed < settle + measure:
        state['capturing'] = True
        records[name] = []
        if len(live(unreal.SkyEnemyPawn)) < enemies:
            unreal.log_error('PERF stopped: %d enemies instead of %d' % (len(live(unreal.SkyEnemyPawn)), enemies))
            unreal.unregister_slate_post_tick_callback(handle)
            finish(pawn)
            return
        console(pawn, 'CsvProfile StartFile=Sky_%s%s.csv' % (name, SUFFIX))
        console(pawn, 'CsvProfile Start')
    elif state['capturing'] and elapsed >= settle + measure:
        state['capturing'] = False
        console(pawn, 'CsvProfile Stop')
        unreal.log('PERF gpu profile of %s' % name)
        console(pawn, 'ProfileGPU')
    elif elapsed >= settle + measure + 3.0:
        if state['index'] + 1 == len(PHASES):
            unreal.unregister_slate_post_tick_callback(handle)
            finish(pawn)
            return
        state.update(index=state['index'] + 1, began=now)
        begin(pawn, PHASES[state['index']])


handle = unreal.register_slate_post_tick_callback(tick)
