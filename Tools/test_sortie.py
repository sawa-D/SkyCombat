"""Plays through sorties by itself and checks the rules: stages, pause, loss, crash, win, and that a retry restores everything.

Run the game with it (one line; a few minutes, mostly the fight at the end; results are in the log as "SORTIE"):
  UnrealEditor-Cmd.exe <SkyCombat.uproject> -game -RenderOffscreen -windowed -ResX=1920 -ResY=1080 -ForceRes -unattended -nosplash
      -ExecCmds="py <this file>"
With SKY_QUICK=1 it only checks the start, the pause menu and the music volume, in about half a minute; with SKY_QUICK=boss only the boss, in about two; with SKY_QUICK=bomb only the bomb, in about one.
"""
import os
import re
import time
import unreal

SYSTEM = unreal.SystemLibrary
failures = []


def live(cls):
    return [a for a in unreal.ObjectIterator(cls) if not a.get_name().startswith('Default__') and a.get_world() and SYSTEM.is_valid(a)]


def check(what, good, detail=''):
    unreal.log('SORTIE %s: %s %s' % ('ok' if good else 'FAILED', what, detail if not good else ''))
    if not good:
        failures.append(what)


def sortie():
    """The sortie's report as a dictionary of texts."""
    return dict(re.findall(r'(\w+)=(\S+)', live(unreal.SkySortie)[0].get_report()))


def pawn():
    return live(unreal.SkyFlightPawn)[0]


def controller():
    return live(unreal.SkyPlayerController)[0]


def music():
    """'PLAYING', 'PAUSED' and so on; None without the music or without sound."""
    for component in unreal.ObjectIterator(unreal.AudioComponent):
        if component.sound and component.sound.get_name() == 'SW_Music' and SYSTEM.is_valid(component):
            return component.get_play_state().name
    return None


def target():
    """Name of the enemy aimed at."""
    found = re.search(r'target=(\S+)', pawn().get_combat_report())
    return found.group(1) if found else None


def gap():
    """Distance between two enemies in the air (m); large when there are not two."""
    places = [enemy.get_actor_location() for enemy in live(unreal.SkyEnemyPawn) if not enemy.get_editor_property('hidden')]
    return (places[0] - places[1]).length() / 100.0 if len(places) == 2 else 1e9


def press(name):
    key = unreal.Key()
    key.import_text(name)
    return controller().press_menu_key(key)


def console(command):
    SYSTEM.execute_console_command(pawn(), command)


def shot(name):
    console('HighResShot 1920x1080 filename=Sortie_%s' % name)


def until(good, seconds):
    """Waits in real time, because the game's stands still in menus."""
    end = time.time() + seconds
    while not good() and time.time() < end:
        yield
    return good()


def wait(seconds):
    yield from until(lambda: False, seconds)


def check_fresh(name, first):
    now, report = sortie(), pawn().get_combat_report()
    check(name + ': first stage, nobody about', now['stage'] == '0' and now['flying'] == '0' and now['kills'] == '0' and float(now['time']) < 1.0, str(now))
    check(name + ': not paused', now['paused'] == '0' and now['state'] == 'running', str(now))
    state = lambda text: re.sub(r' v=\d+', '', text)
    check(name + ': health, ice, water, ammunition and damage as at first', state(report) == state(first), report + ' // ' + first)
    place = (pawn().get_actor_location() - start).length() / 100.0
    check(name + ': back at the start', place < 100.0, '%.0f m' % place)


def boss():
    """The boss's report as a dictionary of texts; empty without one."""
    found = live(unreal.SkyBoss)
    return dict(re.findall(r'(\w+)=(\S+)', found[0].get_report())) if found else {}


def face(place, distance, height):
    """Puts the player at a distance (m) from a place, higher by so much, looking at it."""
    here = place + unreal.Vector(-distance * 100.0, 0.0, height * 100.0)
    look = unreal.MathLibrary.find_look_at_rotation(here, place)
    pawn().set_actor_location_and_rotation(here, look, False, True)


def run_boss(first):
    """Rises, warns and fires, is hidden from by cloud, loses parts, goes down; its hull stops shots and aircraft."""
    for _ in range(5):
        console('sky.SkipStage')
        yield
    yield from wait(0.5)
    check('boss comes', boss().get('engines') == '4' and sortie()['flying'] == '1', str(boss()))
    low = float(boss()['height'])
    yield from wait(5.0)
    shot('8_rising')
    check('boss rises out of the clouds', (yield from until(lambda: boss().get('risen') == '1', 40)) and float(boss()['height']) > low + 1000.0, str(boss()))
    unreal.log('SORTIE boss: %s' % boss())

    # Held in front of it, out of reach of the turrets, in clear air.
    enemy = live(unreal.SkyBoss)[0]
    end, warned, threatened = time.time() + 30, False, False
    shots = {}
    while time.time() < end and not threatened:
        face(enemy.get_actor_location(), 1500.0, 500.0)
        warned = warned or float(boss()['charge']) > 0.3
        if warned and 'warn' not in shots:
            shots['warn'] = shot('9_warning')
        threatened = boss()['salvos'] != '0'
        yield
    check('salvo after a warning', warned and threatened, str(boss()))
    yield from wait(0.5)
    shot('10_salvo')
    yield from wait(1.0)

    # Above it only what is on top can be aimed at, and the other way round.
    face(enemy.get_actor_location(), 300.0, 1200.0)
    yield from wait(0.4)
    above = int(boss()['seen'])
    shot('11_above')
    yield from wait(0.5)
    # Somewhere below that is not inside cloud.
    for aside in (300.0, -300.0, 600.0, -600.0, 0.0, 900.0, -900.0):
        face(enemy.get_actor_location(), aside, -550.0)
        yield from wait(0.4)
        if not pawn().is_in_cloud() and int(boss()['seen']) > 0:
            break
    below = int(boss()['seen'])
    shot('12_below')
    yield from wait(0.5)
    check('the hull hides the far side', 5 <= above <= 10 and 5 <= below <= 11, '%d %d' % (above, below))

    for kind, name, left in ((3, 'turrets', '5'), (2, 'launchers', '3'), (1, 'radar', '0'), (0, 'engines', '3')):
        enemy.break_part(kind)
        yield from wait(0.3)
        check('a broken part is gone: ' + name, boss()[name] == left, str(boss()))
    face(enemy.get_actor_location(), 1000.0, 400.0)
    yield from wait(0.5)
    shot('13_damaged')
    yield from wait(0.5)

    # The player comes back from whatever the boss did meanwhile.
    check('still fighting', sortie()['state'] == 'running', str(sortie()))
    if sortie()['state'] == 'running':
        for _ in range(3):
            enemy.break_part(0)
            yield
        check('four engines win', sortie()['won'] == '1' and sortie()['shot'] == '1' and boss()['dying'] == '1', str(sortie()))
        face(enemy.get_actor_location(), 1300.0, 500.0)
        yield from wait(2.5)
        shot('14_sinking')
    check('results after the boss', (yield from until(lambda: controller().get_menu() == unreal.SkyMenu.RESULT, 15)))
    yield from wait(1.2)
    press('Enter')
    yield
    check_fresh('retry after the boss', first)
    check('no boss left behind', not boss())

    # Into its side.
    for _ in range(5):
        console('sky.SkipStage')
        yield
    yield from until(lambda: boss().get('risen') == '1', 40)
    enemy = live(unreal.SkyBoss)[0]
    # In its way, looking at its nose, fast enough not to drop below it.
    ahead = enemy.get_actor_location() + enemy.get_actor_forward_vector() * 40000.0
    pawn().set_actor_location_and_rotation(ahead, unreal.MathLibrary.find_look_at_rotation(ahead, enemy.get_actor_location()), False, True)
    pawn().get_movement_component().set_editor_property('forward_speed', 20000.0)
    check('flying into the hull is a crash', (yield from until(lambda: sortie()['crashed'] == '1', 12)), str(sortie()))
    check('results after the crash', (yield from until(lambda: controller().get_menu() == unreal.SkyMenu.RESULT, 10)))
    yield from wait(1.2)
    press('Enter')
    yield
    check_fresh('retry after hitting the boss', first)

    # Run over from behind by it.
    for _ in range(5):
        console('sky.SkipStage')
        yield
    yield from until(lambda: boss().get('risen') == '1', 40)
    enemy = live(unreal.SkyBoss)[0]
    ahead = enemy.get_actor_location() + enemy.get_actor_forward_vector() * 15500.0
    pawn().set_actor_location_and_rotation(ahead, enemy.get_actor_rotation(), False, True)
    pawn().get_movement_component().set_editor_property('forward_speed', 4500.0)
    check('being run over by the boss is a crash', (yield from until(lambda: sortie()['crashed'] == '1', 5)), str(sortie()))
    yield from until(lambda: controller().get_menu() == unreal.SkyMenu.RESULT, 10)
    yield from wait(1.2)
    press('Enter')
    yield
    check_fresh('retry after being run over', first)


def run_bomb(first):
    """Goes off by itself and blows cloud away, brings down a fighter, breaks several parts of the boss, comes back with a new sortie."""
    bombs = lambda: int(re.search(r'bombs=(\d+)', pawn().get_combat_report()).group(1))
    sky = live(unreal.SkyCloudscape)[0]
    full = bombs()
    # Into the nearest cloud, from 1500 m away.
    here, found = pawn().get_actor_location(), None
    for ring in range(4, 40):
        for turn in range(0, 360, 15):
            place = here + unreal.MathLibrary.get_forward_vector(unreal.Rotator(0.0, 0.0, turn)) * (ring * 20000.0)
            if sky.get_cloud_depth(place) > 90.0:
                found = place
                break
        if found:
            break
    way = unreal.MathLibrary.normal(found - here)
    pawn().set_actor_location_and_rotation(found - way * 155000.0 + unreal.Vector(0.0, 0.0, 15000.0), unreal.MathLibrary.conv_vector_to_rotator(way), False, True)
    check('a bomb is fired', pawn().drop_bomb() and bombs() == full - 1)
    check('not two at once', not pawn().drop_bomb())
    yield from wait(1.0)
    shot('bomb_1flying')
    yield from wait(1.85)
    for name in ('bomb_2flash', 'bomb_3wave', 'bomb_4after'):
        yield from wait(0.25)
        shot(name)
    yield from wait(1.5)
    check('it blows the cloud away', sky.get_cloud_density(found) == 0.0, str(sky.get_cloud_density(found)))
    shot('bomb_5hole')

    check('first enemy for the bomb', (yield from until(lambda: sortie()['flying'] == '1', 15)))
    kills = sortie()['kills']
    enemy = [one for one in live(unreal.SkyEnemyPawn) if not one.get_editor_property('hidden')][0]
    behind = enemy.get_actor_location() - enemy.get_actor_forward_vector() * 3500.0
    pawn().set_actor_location_and_rotation(behind, enemy.get_actor_rotation(), False, True)
    pawn().get_movement_component().set_editor_property('forward_speed', 30000.0)
    yield
    pawn().drop_bomb()
    check('a bomb that touches a fighter brings it down', (yield from until(lambda: sortie()['kills'] != kills, 2.5)))
    yield from wait(0.2)
    shot('bomb_6fighter')

    while sortie()['stage'] != '5':
        console('sky.SkipStage')
        yield
    yield from until(lambda: boss().get('risen') == '1', 40)
    enemy = live(unreal.SkyBoss)[0]
    # Ahead of it by as far as it flies meanwhile, and a little high because the bomb falls.
    face(enemy.get_actor_location() + enemy.get_velocity() * 1.5 + unreal.Vector(0.0, 0.0, 5000.0), 600.0, 400.0)
    yield
    left = lambda: sum(int(boss()[name]) for name in ('engines', 'radar', 'launchers', 'turrets'))
    before = left()
    check('a bomb for the boss', pawn().drop_bomb())
    yield from until(lambda: left() < before, 4)
    yield from wait(0.1)
    shot('bomb_7boss')
    yield from wait(0.35)
    shot('bomb_8boss')
    yield from wait(0.7)
    shot('bomb_9boss')
    yield from wait(0.5)
    check('a bomb breaks several parts', left() <= before - 2, str(boss()))
    unreal.log('SORTIE boss after one bomb: %s' % boss())
    press('P')
    press('Down')
    press('Enter')
    yield
    check_fresh('retry after bombs', first)
    check('bombs are back', bombs() == full and sky.get_cloud_density(found) > 0.0)


def run():
    global start
    first = pawn().get_combat_report()
    start = pawn().get_actor_location()
    unreal.log('SORTIE first report: ' + first)
    check_fresh('start', first)
    yield from wait(1.0)
    if os.environ.get('SKY_QUICK') == 'bomb':
        yield from wait(8.0)
        yield from run_bomb(first)
        unreal.log('SORTIE finished the bomb, %d failed: %s' % (len(failures), failures))
        return
    if os.environ.get('SKY_QUICK') == 'boss':
        yield from run_boss(first)
        unreal.log('SORTIE finished the boss, %d failed: %s' % (len(failures), failures))
        return

    shot('1_start')
    yield from wait(1.0)

    # Pause in the middle of a fight, inside cloud so that ice would grow.
    check('first enemy comes', (yield from until(lambda: sortie()['flying'] == '1', 10)), str(sortie()))
    shot('2_fight')
    yield from wait(1.0)
    check('pause key opens the menu', press('P') and controller().get_menu() == unreal.SkyMenu.PAUSE)
    yield from wait(0.3)
    before, place = sortie(), pawn().get_actor_location()
    shot('3_pause')
    check('music stops in pause', music() in ('PAUSED', None), str(music()))
    yield from wait(2.0)
    after = sortie()
    check('time stands still in pause', before['time'] == after['time'] and after['paused'] == '1', '%s %s' % (before, after))
    check('aircraft stands still in pause', (pawn().get_actor_location() - place).length() < 1.0)
    press('Down')
    check('down selects the next', controller().get_selected() == 1)
    press('Up')
    press('Up')
    check('up goes round to the last', controller().get_selected() == 5)

    # The volume of the music, put back afterwards because the game keeps it.
    press('Up')
    press('Up')  # DEV ONLY, to be removed with "start at the boss".
    volume = lambda: round(SYSTEM.get_console_variable_float_value('sky.MusicVolume') * 100)
    kept = volume()
    there, back = ('Right', 'Left') if kept < 200 else ('Left', 'Right')
    step = 10 if kept < 200 else -10
    press('Enter')
    check('confirming on the volume does nothing', controller().get_menu() == unreal.SkyMenu.PAUSE and volume() == kept)
    press(there)
    yield from wait(0.5)
    check('sideways changes the volume', volume() == kept + step, '%d %d' % (kept, volume()))
    check('music plays while its volume is changed', music() in ('PLAYING', None), str(music()))
    shot('3_volume')
    yield from wait(1.0)
    press(back)
    check('and back', volume() == kept, '%d %d' % (kept, volume()))
    for _ in range(21):
        press('Left')
    check('volume ends at 0', volume() == 0, str(volume()))
    for _ in range(21):
        press('Right')
    check('volume ends at 200', volume() == 200, str(volume()))
    for _ in range((200 - kept) // 10):
        press('Left')
    check('volume as before', volume() == kept, '%d %d' % (kept, volume()))

    press('Up')
    press('Enter')
    check('the controls are shown', controller().get_menu() == unreal.SkyMenu.CONTROLS)
    yield from wait(0.5)
    check('the music stops behind them', music() in ('PAUSED', None), str(music()))
    shot('3_controls')
    yield from wait(1.0)
    press('Enter')
    check('back to the pause menu', controller().get_menu() == unreal.SkyMenu.PAUSE and controller().get_selected() == 2)
    press('Enter')
    press('P')
    check('the pause key goes back as well', controller().get_menu() == unreal.SkyMenu.PAUSE and sortie()['paused'] == '1')
    press('Down')
    press('Down')
    yield from wait(0.5)
    check('music stops again on another item', music() in ('PAUSED', None), str(music()))
    press('Right')
    check('sideways does nothing elsewhere', volume() == kept)
    press('Down')  # DEV ONLY, to be removed with "start at the boss".
    press('Down')
    press('Enter')
    yield from wait(0.5)
    check('music goes on', music() in ('PLAYING', None), str(music()))
    check('continue goes on', sortie()['paused'] == '0' and controller().get_menu() == unreal.SkyMenu.NONE)
    if os.environ.get('SKY_QUICK'):
        unreal.log('SORTIE finished the quick part, %d failed: %s' % (len(failures), failures))
        return

    # Damage, use ammunition, then retry from the pause menu.
    console('sky.Autopilot 1')
    yield from wait(4.0)
    console('sky.Autopilot 0')
    pawn().test_hit(90.0, 0.0)
    yield from wait(1.5)
    pawn().test_hit(-90.0, 0.0)
    yield from wait(0.3)
    unreal.log('SORTIE worn: ' + pawn().get_combat_report())
    press('P')
    press('Down')
    press('Enter')
    yield
    check_fresh('retry from pause', first)

    # Shot down: six breaks.
    for hit in range(6):
        pawn().test_hit(60.0 * hit, 0.0)
        yield from wait(1.4)
    check('shot down ends the sortie', pawn().is_shot_down() and sortie()['state'] != 'running', str(sortie()))
    check('results appear by themselves', (yield from until(lambda: controller().get_menu() == unreal.SkyMenu.RESULT, 8)))
    result = sortie()
    check('lost, rank C, 6 breaks', result['won'] == '0' and result['rank'] == 'C' and result['breaks'] == '6' and result['monitors'] in ('37', '38') and result['paused'] == '1', str(result))
    press('Enter')
    check('music plays behind the results', music() in ('PLAYING', None), str(music()))
    check('too early to choose', controller().get_menu() == unreal.SkyMenu.RESULT)
    yield from wait(1.0)
    shot('4_lost')
    yield from wait(1.0)
    press('Enter')
    yield
    check_fresh('retry after being shot down', first)

    # Into the sea.
    low = pawn().get_actor_location()
    low.z = 1000.0
    pawn().set_actor_location_and_rotation(low, unreal.Rotator(0.0, -40.0, 0.0), False, True)
    check('crash leads to the results', (yield from until(lambda: controller().get_menu() == unreal.SkyMenu.RESULT, 12)), str(sortie()))
    result = sortie()
    check('crash is a loss', result['won'] == '0' and result['crashed'] == '1' and result['rank'] == 'C', str(result))
    yield from wait(1.0)
    press('SpaceBar')
    yield
    check_fresh('retry after a crash', first)

    # Stages in order; the last one done is a win, and nothing takes it away.
    seen = []
    for _ in range(6):
        seen.append(sortie()['stage'])
        yield from wait(0.3)
        console('sky.SkipStage')
        yield from wait(0.2)
    check('six stages in order', seen == ['0', '1', '2', '3', '4', '5'], str(seen))
    check('last stage done wins', sortie()['won'] == '1' and sortie()['rank'] == 'S', str(sortie()))
    for _ in range(3):
        pawn().test_hit(0.0, 0.0)
    check('no harm after winning', not pawn().is_shot_down() and 'hp=100' in pawn().get_combat_report(), pawn().get_combat_report())
    check('results after winning', (yield from until(lambda: controller().get_menu() == unreal.SkyMenu.RESULT, 8)))
    yield from wait(1.2)
    shot('5_won')
    yield from wait(1.0)
    press('Enter')
    yield
    check_fresh('retry after winning', first)

    # Two at the same time.
    for _ in range(3):
        console('sky.SkipStage')
        yield
    yield from wait(0.5)
    check('two enemies come together', sortie()['flying'] == '2' and sortie()['left'] == '2', str(sortie()))
    check('side by side', 200.0 < gap() < 900.0, '%.0f m' % gap())
    yield from wait(1.5)
    enemies = live(unreal.SkyEnemyPawn)
    shot('6_two')
    first_target = target()
    pawn().switch_target()
    yield from wait(0.5)
    second_target = target()
    check('the button aims at the other', {first_target, second_target} == {enemy.get_name() for enemy in enemies}, '%s %s' % (first_target, second_target))
    [enemy for enemy in enemies if enemy.get_name() == second_target][0].shoot_down()
    yield from wait(0.5)
    check('one down: the aim moves to the other', target() == first_target and sortie()['left'] == '1' and sortie()['stage'] == '3', str(sortie()))
    [enemy for enemy in live(unreal.SkyEnemyPawn) if enemy.get_name() == first_target][0].shoot_down()
    yield from wait(0.5)
    check('both down: next stage', sortie()['stage'] == '4' and sortie()['kills'] == '2', str(sortie()))
    press('P')
    press('Down')
    press('Enter')
    yield
    check_fresh('retry after two enemies', first)

    # DEV ONLY, to be removed with "start at the boss": worn, then straight to the boss as if new.
    pawn().test_hit(90.0, 0.0)
    yield from wait(0.3)
    press('P')
    press('Up')
    press('Up')
    yield from wait(0.3)
    shot('dev_menu')
    yield from wait(1.0)
    press('Enter')
    yield from wait(0.5)
    now = sortie()
    check('start at the boss', boss().get('engines') == '4' and now['stage'] == '5' and now['paused'] == '0' and pawn().get_breaks() == 0 and controller().get_menu() == unreal.SkyMenu.NONE, str(now))
    press('P')
    press('Down')
    press('Enter')
    yield
    check_fresh('retry after starting at the boss', first)

    yield from run_boss(first)
    yield from run_bomb(first)

    # For real: the computer flies, up to the results, whoever wins.
    console('sky.Autopilot 1')
    for attempt in range(1):
        most, nearest, began = 0, 1e9, time.time()
        while controller().get_menu() != unreal.SkyMenu.RESULT and time.time() - began < 900:
            most = max(most, int(sortie()['flying']))
            nearest = min(nearest, gap())
            yield
        result = sortie()
        unreal.log('SORTIE played: %s' % result)
        check('flown sortie %d reaches the results' % (attempt + 1), result['state'] == 'result')
        unreal.log('SORTIE nearest the two enemies came to each other: %.0f m' % nearest)
        check('never more than two', most <= 2, str(most))
        check('the two do not collide', nearest > 40.0, '%.0f m' % nearest)
        check('kills fit the outcome', (result['shot'] == '4') if result['won'] == '1' else int(result['shot']) < 4, str(result))
        yield from wait(1.5)
        shot('7_flown%d' % (attempt + 1))
        yield from wait(1.0)
        press('Enter')
        yield
    unreal.log('SORTIE finished, %d failed: %s' % (len(failures), failures))


state = {'steps': None}


def tick(delta):
    if state['steps'] is None:
        if not (live(unreal.SkySortie) and live(unreal.SkyFlightPawn)):
            return
        state['steps'] = run()
    try:
        next(state['steps'])
        return
    except StopIteration:
        pass
    except Exception as error:
        unreal.log_error('SORTIE FAILED with an error: %r' % error)
    unreal.unregister_slate_post_tick_callback(handle)
    SYSTEM.quit_game(pawn(), None, unreal.QuitPreference.QUIT, False)


handle = unreal.register_slate_post_tick_callback(tick)
