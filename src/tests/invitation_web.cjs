// Check the installed site launcher with a fake DOM. No browser/network access.
const fs = require('node:fs')
const path = require('node:path')
const vm = require('node:vm')
const assert = require('node:assert/strict')
const source = fs.readFileSync(path.join(__dirname, '../../web/connect.js'), 'utf8')
const base = {v:1, mode:'frp', ip:'8.8.8.8', tcp:30001, udp:30002, key:'sample-peer-test'}
const v6 = '2606:4700:4700::1111'
for (const invite of [
  {...base, mode:'lan', ip:'192.168.1.20'}, base,
  {...base, ip:v6, route:'public-ipv6'},
  {...base, route:'public-ipv4', ip6:v6},
  {...base, route:'public-ipv4', ip6:v6, probe:1},
  {...base, probe:1, alt6:{ip:v6, tcp:14741, udp:14740}}
]) {
  const token = Buffer.from(JSON.stringify(invite)).toString('base64url')
  const targets = []
  const button = {hidden:true, addEventListener(){}}
  vm.runInNewContext(source, {
    atob, URL, history:{replaceState(){}}, location:{hash:'#'+token, pathname:'/connect.html', assign: url=>targets.push(url)},
    document:{getElementById: id => id==='launch' ? button : {}}
  })
  assert.equal(button.hidden,false)
  assert.deepEqual(targets,['ministream://connect/#'+token])
}
console.log('PASS  Web invitation handoff keeps the complete payload for 6 route combinations')
