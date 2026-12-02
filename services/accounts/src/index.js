// Xenia accounts Worker: passwordless email-code sign-in, refresh tokens per device, Account page actions,
// and short-lived signed game tickets the always-on server checks offline (HMAC, shared key).
// Never logs or returns codes, tokens or email addresses (except the dev-only devCode on a local wrangler dev).
import { json, err, readJson, rateOk, randomHex, randomToken, sha256, safeEqual, now } from './util.js';

const MIN = 60e3, HOUR = 60 * MIN, DAY = 24 * HOUR;
const CODE_TTL = 10 * MIN;
const DEVICE_TTL = 180 * DAY;   // sliding: renewed every time the device refreshes
const TICKET_TTL_S = 10 * 60;   // game ticket: enough to connect, useless soon after

const normEmail = (e) => String(e || '').trim().toLowerCase();
const emailOk = (e) => e.length <= 254 && /^[^\s@]+@[^\s@]+\.[^\s@]{2,}$/.test(e);
const emailHash = (env, e) => sha256((env.EMAIL_PEPPER || '') + '|' + e);
const hint = (e) => { const [u, d] = e.split('@'); return (u[0] || '') + '***@' + d; };
const cleanName = (n) => String(n || '').replace(/\s+/g, ' ').trim();
const nameOk = (n) => /^[A-Za-z0-9][A-Za-z0-9 _-]{1,14}[A-Za-z0-9]$/.test(n);
const BAD = ['fuck', 'shit', 'cunt', 'nigg', 'fag', 'rape', 'nazi', 'admin', 'xenia', 'moderator'];
const nameClean = (n) => !BAD.some((b) => n.toLowerCase().replace(/[^a-z]/g, '').includes(b));
const isLocal = (url) => ['127.0.0.1', 'localhost', '[::1]'].includes(url.hostname);
const code6 = () => String(crypto.getRandomValues(new Uint32Array(1))[0] % 1e6).padStart(6, '0');
const hex = (b) => [...new Uint8Array(b)].map((x) => x.toString(16).padStart(2, '0')).join('');
const strHex = (s) => hex(new TextEncoder().encode(s));

export default {
  async fetch(req, env) {
    const url = new URL(req.url);
    try { return await route(req, env, url); }
    catch (e) { console.error('[xacct] ' + (e && e.name) + ' at ' + url.pathname); return err('server', 500); }
  },
};

async function route(req, env, url) {
  const p = url.pathname, M = req.method;
  if (p === '/health') return json({ ok: true });
  if (M !== 'POST') return err('not_found', 404);
  const ip = req.headers.get('CF-Connecting-IP') || '127.0.0.1';
  if (!(await rateOk(env.DB, 'ip:' + ip, 120, MIN))) return err('slow_down', 429);
  const b = (await readJson(req)) || {};
  switch (p) {
    case '/v1/code': return sendSignInCode(env, url, ip, b);
    case '/v1/verify': return verifySignIn(env, ip, b);
    case '/v1/refresh': return withDevice(env, b, refresh);
    case '/v1/name': return withDevice(env, b, setName);
    case '/v1/email/code': return withDevice(env, b, (env2, d, b2) => sendEmailChangeCode(env2, url, ip, d, b2));
    case '/v1/email/confirm': return withDevice(env, b, confirmEmailChange);
    case '/v1/devices': return withDevice(env, b, listDevices);
    case '/v1/devices/revoke': return withDevice(env, b, revokeDevice);
    case '/v1/signout': return withDevice(env, b, signOut);
    case '/v1/signout-all': return withDevice(env, b, signOutAll);
  }
  return err('not_found', 404);
}

async function mail(env, url, to, subject, text) {
  if (env.MAIL_MODE === 'dev' && isLocal(url)) return { dev: true };
  const from = { email: env.MAIL_FROM || 'noreply@thinkcore.io', name: 'Xenia' };
  if (env.EMAIL && env.EMAIL.send) { await env.EMAIL.send({ to, from, subject, text }); return {}; }
  throw new Error('mail not configured');
}

// code requests: at most 1 a minute and 5 an hour per address, 20 an hour per IP
async function codeLimits(env, ip, eh, purpose) {
  return (await rateOk(env.DB, 'c1:' + purpose + eh, 1, MIN)) && (await rateOk(env.DB, 'ch:' + eh, 5, HOUR)) && (await rateOk(env.DB, 'cip:' + ip, 20, HOUR));
}
async function putCode(env, k, accountId) {
  const code = code6();
  await env.DB.prepare(`INSERT INTO codes (k, code_hash, account_id, expires, attempts) VALUES (?1, ?2, ?3, ?4, 0)
    ON CONFLICT(k) DO UPDATE SET code_hash = ?2, account_id = ?3, expires = ?4, attempts = 0`).bind(k, await sha256(k + '|' + code), accountId, now() + CODE_TTL).run();
  return code;
}
// checks a code; burns it on success, counts the attempt otherwise (5 tries)
async function takeCode(env, k, code, consume = true) {
  if (!/^\d{6}$/.test(String(code || ''))) return null;
  const row = await env.DB.prepare('SELECT * FROM codes WHERE k = ?').bind(k).first();
  if (!row || row.expires < now() || row.attempts >= 5) return null;
  if (!safeEqual(row.code_hash, await sha256(k + '|' + code))) { await env.DB.prepare('UPDATE codes SET attempts = attempts + 1 WHERE k = ?').bind(k).run(); return null; }
  if (consume) await env.DB.prepare('DELETE FROM codes WHERE k = ?').bind(k).run();
  return row;
}

async function sendSignInCode(env, url, ip, b) {
  const email = normEmail(b.email);
  if (!emailOk(email)) return err('email');
  const eh = await emailHash(env, email);
  if (!(await codeLimits(env, ip, eh, 'in'))) return err('slow_down', 429);
  const code = await putCode(env, 'in|' + eh, null);
  const sent = await mail(env, url, email, `Your Xenia code: ${code}`, `Your Xenia sign-in code is ${code}\n\nType it into the game. It works for 10 minutes.\nIf you didn't ask for it, you can ignore this email.`);
  const exists = !!(await env.DB.prepare('SELECT 1 FROM accounts WHERE email_hash = ?').bind(eh).first());
  return json({ ok: true, newAccount: !exists, ...(sent.dev ? { devCode: code } : {}) });
}

async function verifySignIn(env, ip, b) {
  const email = normEmail(b.email);
  if (!emailOk(email)) return err('email');
  if (!(await rateOk(env.DB, 'v:' + ip, 30, HOUR))) return err('slow_down', 429);
  const eh = await emailHash(env, email);
  const k = 'in|' + eh;
  let acct = await env.DB.prepare('SELECT * FROM accounts WHERE email_hash = ?').bind(eh).first();
  let name = null;
  if (!acct) {
    // first sign-in: the player picks a name; keep the code alive until the name is acceptable
    name = cleanName(b.name);
    if (!(await takeCode(env, k, b.code, false))) return err('code', 401);
    if (!name) return json({ needName: true });
    if (!nameOk(name) || !nameClean(name)) return err('name_bad');
    if (await env.DB.prepare('SELECT 1 FROM accounts WHERE name_key = ?').bind(name.toLowerCase()).first()) return err('name_taken', 409);
  }
  if (!(await takeCode(env, k, b.code, true))) return err('code', 401);
  if (!acct) {
    const id = randomHex(12);
    await env.DB.prepare('INSERT INTO accounts (id, email_hash, email_hint, name, name_key, created) VALUES (?, ?, ?, ?, ?, ?)').bind(id, eh, hint(email), name, name.toLowerCase(), now()).run();
    acct = { id, name, email_hint: hint(email) };
  }
  const token = randomToken(32);
  const label = String(b.device || 'PC').replace(/[^\w .\-()]/g, '').slice(0, 40) || 'PC';
  await env.DB.prepare('INSERT INTO devices (id, account_id, token_hash, label, created, last_seen, expires) VALUES (?, ?, ?, ?, ?, ?, ?)').bind(randomHex(8), acct.id, await sha256(token), label, now(), now(), now() + DEVICE_TTL).run();
  return json({ refresh: token, account: pub(acct), ticket: await gameTicket(env, acct) });
}

const pub = (a) => ({ id: a.id, name: a.name, email: a.email_hint });

async function withDevice(env, b, fn) {
  if (typeof b.refresh !== 'string' || b.refresh.length < 20 || b.refresh.length > 100) return err('signin', 401);
  const th = await sha256(b.refresh);
  const d = await env.DB.prepare('SELECT d.*, a.name, a.email_hint, a.name_key FROM devices d JOIN accounts a ON a.id = d.account_id WHERE d.token_hash = ?').bind(th).first();
  if (!d || d.expires < now()) return err('signin', 401);
  if (!(await rateOk(env.DB, 'acct:' + d.account_id, 60, MIN))) return err('slow_down', 429);
  return fn(env, d, b);
}
const acctOf = (d) => ({ id: d.account_id, name: d.name, email_hint: d.email_hint });

// game ticket: v1.<account>.<exp>.<hex name>.<hex HMAC-SHA1(key, "v1.<account>.<exp>.<hex name>")>
async function gameTicket(env, a) {
  if (!env.TICKET_KEY) throw new Error('ticket key missing');
  const body = `v1.${a.id}.${Math.floor(now() / 1000) + TICKET_TTL_S}.${strHex(a.name)}`;
  const key = await crypto.subtle.importKey('raw', new TextEncoder().encode(env.TICKET_KEY), { name: 'HMAC', hash: 'SHA-1' }, false, ['sign']);
  return body + '.' + hex(await crypto.subtle.sign('HMAC', key, new TextEncoder().encode(body)));
}

async function refresh(env, d) {
  await env.DB.prepare('UPDATE devices SET last_seen = ?, expires = ? WHERE id = ?').bind(now(), now() + DEVICE_TTL, d.id).run();
  return json({ account: pub(acctOf(d)), ticket: await gameTicket(env, acctOf(d)) });
}

async function setName(env, d, b) {
  const name = cleanName(b.name);
  if (!nameOk(name) || !nameClean(name)) return err('name_bad');
  if (!(await rateOk(env.DB, 'nm:' + d.account_id, 5, DAY))) return err('slow_down', 429);
  if (name.toLowerCase() !== d.name_key && await env.DB.prepare('SELECT 1 FROM accounts WHERE name_key = ?').bind(name.toLowerCase()).first()) return err('name_taken', 409);
  await env.DB.prepare('UPDATE accounts SET name = ?, name_key = ? WHERE id = ?').bind(name, name.toLowerCase(), d.account_id).run();
  return json({ account: pub({ ...acctOf(d), name }) });
}

async function sendEmailChangeCode(env, url, ip, d, b) {
  const email = normEmail(b.email);
  if (!emailOk(email)) return err('email');
  const eh = await emailHash(env, email);
  if (await env.DB.prepare('SELECT 1 FROM accounts WHERE email_hash = ?').bind(eh).first()) return err('email_taken', 409);
  if (!(await codeLimits(env, ip, eh, 'chg'))) return err('slow_down', 429);
  const code = await putCode(env, 'chg|' + eh, d.account_id);
  const sent = await mail(env, url, email, `Your Xenia code: ${code}`, `Use ${code} to move your Xenia account to this email address. It works for 10 minutes.\nIf you didn't ask for it, you can ignore this email.`);
  return json({ ok: true, ...(sent.dev ? { devCode: code } : {}) });
}

async function confirmEmailChange(env, d, b) {
  const email = normEmail(b.email);
  if (!emailOk(email)) return err('email');
  const eh = await emailHash(env, email);
  const row = await takeCode(env, 'chg|' + eh, b.code, true);
  if (!row || row.account_id !== d.account_id) return err('code', 401);
  if (await env.DB.prepare('SELECT 1 FROM accounts WHERE email_hash = ?').bind(eh).first()) return err('email_taken', 409);
  await env.DB.prepare('UPDATE accounts SET email_hash = ?, email_hint = ? WHERE id = ?').bind(eh, hint(email), d.account_id).run();
  return json({ account: pub({ ...acctOf(d), email_hint: hint(email) }) });
}

async function listDevices(env, d) {
  const { results } = await env.DB.prepare('SELECT id, label, created, last_seen FROM devices WHERE account_id = ? AND expires > ? ORDER BY last_seen DESC LIMIT 50').bind(d.account_id, now()).all();
  return json({ devices: results.map((r) => ({ id: r.id, label: r.label, created: r.created, lastSeen: r.last_seen, current: r.id === d.id })) });
}
async function revokeDevice(env, d, b) {
  await env.DB.prepare('DELETE FROM devices WHERE id = ? AND account_id = ?').bind(String(b.id || ''), d.account_id).run();
  return json({ ok: true });
}
async function signOut(env, d) { await env.DB.prepare('DELETE FROM devices WHERE id = ?').bind(d.id).run(); return json({ ok: true }); }
async function signOutAll(env, d) { await env.DB.prepare('DELETE FROM devices WHERE account_id = ?').bind(d.account_id).run(); return json({ ok: true }); }
