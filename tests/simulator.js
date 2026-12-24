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
let now = 0
const timers = new Map()
const context = vm.createContext({
  document, window: {}, performance: { now: () => now },
  setTimeout(fn, ms) { timers.set(fn, now + ms); return fn },
  clearTimeout(fn) { timers.delete(fn) },
  setInterval(fn) { context.refresh = fn }
})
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
