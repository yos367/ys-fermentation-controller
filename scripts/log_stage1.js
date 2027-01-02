// Stage 1 recorder (read-only): one CSV line every 5 s from the controller.
// Usage: node scripts/log_stage1.js <minutes> [name]   -> data/<name>.csv (appends)
const fs = require('fs'), path = require('path');
const minutes = +process.argv[2] || 60, name = process.argv[3] || 'stage1';
const dir = path.join(__dirname, '..', 'data'); fs.mkdirSync(dir, { recursive: true });
const file = path.join(dir, name + '.csv');
if (!fs.existsSync(file)) fs.writeFileSync(file, 'time,uptime_s,liquid_c,air_c,room_c,set_pct,actual_pct,valve,protection,compressor\n');
let last = 0;
function connect() {
  const ws = new WebSocket('ws://192.168.1.110:81/');
  let seen = Date.now(), dead = false;
  const again = () => { if (dead) return; dead = true; clearInterval(watch); try { ws.close(); } catch {} setTimeout(connect, 3000); };
  const watch = setInterval(() => { if (Date.now() - seen > 15000) again(); }, 3000);
  ws.onerror = again; ws.onclose = again;
  ws.onmessage = e => {
    let s; try { s = JSON.parse(e.data).status; } catch { return; }
    if (!s || dead) return;
    seen = Date.now();
    if (seen - last < 4900) return;
    last = seen;
    const t = s.temps, h = s.hotgas, o = s.outputs;
    fs.appendFileSync(file, [new Date().toISOString(), s.uptime_s, t.liquid.c, t.air.c, t.room.c, h.set_pct, o.hotgas_pct,
      +o.hotgas_relay, h.protection, +o.compressor_relay].map(v => v ?? '').join(',') + '\n');
  };
}
connect();
setTimeout(() => process.exit(), minutes * 60000);
