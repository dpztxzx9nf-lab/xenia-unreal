// Test-only stand-in for the GitHub releases feed on 127.0.0.1 (used by e2e-update.ps1; never shipped to players).
// Serves the files in <dir>. /late.json answers like latest-old.json until a file named late.go appears, then like latest.json.
import http from 'node:http'; import fs from 'node:fs'; import path from 'node:path';
const dir = process.argv[2], port = Number(process.argv[3] || 8801);
http.createServer((req, res) => {
  let name = decodeURIComponent((req.url || '/').split('?')[0]).replace(/^\/+/, '');
  if (name === 'late.json') name = fs.existsSync(path.join(dir, 'late.go')) ? 'latest.json' : 'latest-old.json';
  const f = path.join(dir, path.basename(name));
  console.log('feed', req.method, req.url, fs.existsSync(f) ? 'ok' : '404');
  if (!fs.existsSync(f)) { res.writeHead(404); return res.end('no'); }
  res.writeHead(200, { 'content-type': f.endsWith('.json') ? 'application/json' : 'application/octet-stream', 'content-length': fs.statSync(f).size });
  fs.createReadStream(f).pipe(res);
}).listen(port, '127.0.0.1', () => console.log('feed on', port));
