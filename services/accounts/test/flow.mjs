// End-to-end check against a local `wrangler dev` (MAIL_MODE=dev returns devCode on localhost only).
import crypto from 'node:crypto';
const B = process.env.XACCT || 'http://127.0.0.1:8799';
const KEY = process.env.TICKET_KEY || 'local-test-ticket-key';
let n = 0, bad = 0;
const ok = (c, m) => { n++; if (!c) { bad++; console.log('FAIL', m); } else console.log('ok  ', m); };
const post = async (p, b, ip = '10.0.0.' + (1 + (n % 200))) => { const r = await fetch(B + p, { method: 'POST', headers: { 'content-type': 'application/json', 'CF-Connecting-IP': ip }, body: JSON.stringify(b) }); return { s: r.status, j: await r.json() }; };
const checkTicket = (t) => { const i = t.lastIndexOf('.'); const body = t.slice(0, i); const mac = crypto.createHmac('sha1', KEY).update(body).digest('hex'); return mac === t.slice(i + 1) ? body.split('.') : null; };
const email = `p${Date.now()}@example.com`, name = 'Tester' + (Date.now() % 10000);

let r = await post('/v1/code', { email });
ok(r.s === 200 && r.j.newAccount && /^\d{6}$/.test(r.j.devCode), 'code sent to a new address');
const code = r.j.devCode;
r = await post('/v1/code', { email }); ok(r.s === 429, 'second code within a minute is rate-limited');
r = await post('/v1/verify', { email, code: code === '000000' ? '111111' : '000000' }); ok(r.s === 401, 'wrong code rejected');
r = await post('/v1/verify', { email, code }); ok(r.s === 200 && r.j.needName, 'first sign-in asks for a name (code kept)');
r = await post('/v1/verify', { email, code, name: 'x' }); ok(r.s === 400 && r.j.error === 'name_bad', 'too-short name rejected');
r = await post('/v1/verify', { email, code, name, device: 'TEST-PC' });
ok(r.s === 200 && r.j.refresh && r.j.account.name === name && r.j.account.email.includes('***@'), 'signed in with name, masked email');
const refresh = r.j.refresh, acct = r.j.account.id;
const tk = checkTicket(r.j.ticket); ok(tk && tk[1] === acct && Buffer.from(tk[3], 'hex').toString() === name && +tk[2] > Date.now() / 1000, 'game ticket HMAC verifies, carries account id and name');
r = await post('/v1/verify', { email, code, name }); ok(r.s === 401, 'code is single-use');
r = await post('/v1/refresh', { refresh }); ok(r.s === 200 && checkTicket(r.j.ticket), 'refresh gives a fresh ticket (stay signed in)');
r = await post('/v1/name', { refresh, name: name + 'b' }); ok(r.s === 200 && r.j.account.name === name + 'b', 'change name');
const e2 = 'n' + email;
r = await post('/v1/email/code', { refresh, email: e2 }); ok(r.s === 200 && r.j.devCode, 'email-change code sent to the new address');
const c2 = r.j.devCode;
r = await post('/v1/email/confirm', { refresh, email: e2, code: c2 }); ok(r.s === 200 && r.j.account.email.startsWith('n***@'), 'email changed after code');
// second device
let r2 = await post('/v1/code', { email: e2 }); r2 = await post('/v1/verify', { email: e2, code: r2.j.devCode, device: 'LAPTOP-2' });
ok(r2.s === 200 && r2.j.account.id === acct, 'new email signs in to the same account');
r = await post('/v1/devices', { refresh }); ok(r.s === 200 && r.j.devices.length === 2 && r.j.devices.some((d) => d.current), 'device list shows both, marks this one');
r = await post('/v1/signout-all', { refresh }); ok(r.s === 200, 'sign out everywhere');
r = await post('/v1/refresh', { refresh }); ok(r.s === 401, 'old token dead');
r = await post('/v1/refresh', { refresh: r2.j.refresh }); ok(r.s === 401, 'other device dead too');
// per-address hourly limit
const e3 = `q${Date.now()}@example.com`; let lim = 0;
for (let i = 0; i < 3; i++) { const x = await post('/v1/code', { email: e3 }); if (x.s === 429) lim++; }
ok(lim === 2, 'per-address limit holds');
console.log(`${n - bad}/${n} passed`); process.exit(bad ? 1 : 0);
