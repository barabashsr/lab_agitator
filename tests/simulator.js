// Run the self-contained operator simulator with a manual clock and no browser.
const assert = require('node:assert/strict')
const fs = require('node:fs')
const vm = require('node:vm')
const html = fs.readFileSync(require.resolve('../docs/agitator.html'), 'utf8')
const script = html.split('<script>')[1].split('</script>')[0]
const controls = {}
const document = {
  getElementById(id) {
    return controls[id] ??= {
      selectedIndex: 0, blur() {}, setPointerCapture() {},
      getContext: () => ({
        createImageData: () => ({ data: new Uint8Array(128 * 64 * 4) }),
        putImageData() {}
      })
    }
  }
}
let now = 0, writes = 0
const storage = new Map()
const localStorage = {
  getItem(key) { return storage.get(key) ?? null },
  setItem(key, value) { storage.set(key, value); writes++ }
}
const timers = new Map()
const boot = () => vm.createContext({
  document, localStorage, window: {}, performance: { now: () => now },
  setTimeout(fn, ms) { timers.set(fn, now + ms); return fn },
  clearTimeout(fn) { timers.delete(fn) },
  setInterval(fn) { context.refresh = fn }
})
let context = boot()
const run = code => vm.runInContext(code, context)
const check = expression => assert.ok(run(expression), expression)
function advance(ms) {
  now += ms
  for (const [fn, time] of timers) {
    if (time <= now) { timers.delete(fn); fn() }
  }
  context.refresh()
}
const pointer = { isPrimary: true, button: 0, pointerId: 1, preventDefault() {} }
const space = { key: ' ', target: {}, preventDefault() {} }
function tap() {
  controls.start.onpointerdown(pointer)
  advance(100)
  controls.start.onpointerup(pointer)
  controls.start.onclick({ detail: 1 })
}
run(script)
tap()
check('state===0 && rpm===0')
run('press();turn(1);press();turn(1);press();turn(1);turn(1);press()')
tap()
advance(1250)
check('state===1 && rpm===1 && duration===10 && elapsed===1250')
tap()
advance(3000)
check('state===2 && elapsed===1250 && runtime===1250')
document.onkeydown(space)
advance(100)
check('state===2')
document.onkeyup(space)
run('press();turn(-1)')
advance(3000)
check('state===1 && rpm===0 && elapsed===4250 && remaining()===6')
run('turn(-1)')
check('state===1 && rpm===-1')
document.onkeydown(space)
advance(1999)
check('state===2 && elapsed===4250')
advance(1)
document.onkeyup(space)
check('state===0 && !elapsed && !runtime && remaining()===10')
controls.start.onpointerdown(pointer)
advance(2000)
controls.start.onpointerup(pointer)
check('state===0')
tap()
run('reset()')
advance(10000)
check('state===0 && rpm===0 && remaining()===10')
console.log('Simulator tap, hold, pause, reversal and timeout checks passed.')
run('rpm=-3;field=2;press();press()')
check('options().join() === "SAVE,BACK"')
run('press();rpm=7;duration=30')
tap()
advance(1500)
run('field=2;press();press()')
check('options().join() === "LOAD,SAVE,BACK"')
run('press();press()')
check('menu===1 && state===1 && elapsed===1500 && rpm===7')
tap()
run('field=2;press();press();press();turn(1)')
check('options()[choice]==="STOP+LOAD" && state===2')
run('press()')
check('state===0 && rpm===-3 && duration===10 && !runtime && !elapsed')
console.log('Preset save, cancel and stop before loading passed.')
assert.equal(writes, 1)
run('duration=900')
tap()
advance(59999 - now)
assert.equal(writes, 1)
advance(1)
assert.equal(writes, 2)
advance(60000)
assert.equal(writes, 2)
check('state===1 && remaining()<900')
context = boot()
run(script)
check('!state && rpm===-3 && duration===900 && !elapsed && !runtime && slots[0].duration===10')
advance(60000)
assert.equal(writes, 2)
run('rpm=0;duration=0')
advance(60000)
assert.equal(writes, 3)
context = boot()
run(script)
check('!state && !rpm && !duration')
console.log('Minute saves, unchanged settings and stopped reload checks passed.')
storage.set('lab-agitator.presets.v1', JSON.stringify([null,null,null,null,{rpm:5,duration:40}]))
context=boot()
run(script)
check('slots.length===10 && slots[4].rpm===5 && slots[9]===null')
run('rpm=-20;duration=35;field=2;press();turn(-1);turn(-1);press();press()')
check('slots[9].rpm===-20 && slots[4].duration===40')
context=boot()
run(script)
run('field=2;press();turn(-1);turn(-1);press();press()')
check('rpm===-20 && duration===35 && state===0 && slots[4].rpm===5')
run('field=2;press();turn(1);press()')
check('!slot && !menu')
console.log('P1–P5 migration, P10 save, reload and BACK passed.')
check('screen()[2*128+60]===0')
controls.link.selectedIndex=1
check('screen()[2*128+63]===1 && screen()[8*128+63]===0')
controls.link.selectedIndex=2
check('screen()[2*128+63]===0 && screen()[8*128+63]===0')
run('field=2;begin()')
advance(2000)
run('release();turn(1)')
check('pairUntil && field===2 && !state && !menu')
tap()
check('!state && !pairUntil')
run('begin()')
advance(2000)
run('release()')
check('pairUntil>0')
advance(120000)
check('!pairUntil && !state')
console.log('OLED connection indicator, pairing cancellation and expiry passed.')
run('home(); setSpeed(-1600); duration=0; carry=0;last=performance.now()')
check('rpm===-1500')
tap()
advance(7500)
check('state===1 && drive===-1500')
controls.start.onpointerdown(pointer)
advance(2000)
controls.start.onpointerup(pointer)
check('state===0 && slowing() && drive===-1100 && rpm===-1500')
tap()
check('state===0 && slowing()')
advance(5400)
check('!state && !drive && !slowing()')
run('setSpeed(1600);duration=10')
tap()
advance(5000)
check('rpm===1500 && drive===1000')
advance(2500)
check('drive===500')
advance(2500)
check('!state && !drive')
console.log('Full-range ramp, stop hold, restart lock and timed braking passed.')
