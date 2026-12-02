# Xenia accounts (Cloudflare Worker)

Passwordless player accounts for the always-on Xenia server: email -> 6-digit code (from noreply@thinkcore.io via
Cloudflare Email Sending) -> signed in. Each PC keeps a refresh token (DPAPI-protected on Windows) and trades it for a
10-minute game ticket on every join. The game server checks tickets offline with the shared `TICKET_KEY`.

- Codes: 6 digits, expire after 10 minutes, 5 tries, stored hashed, single use.
- Limits: 1 code a minute per address and purpose, 5 an hour per address, 20 an hour per IP; 120 requests a minute
  per IP; 30 verifies an hour per IP; name changes 5 a day.
- Refresh tokens: 32 random bytes, only the SHA-256 is stored, 180-day sliding expiry. Emails are stored as a peppered
  hash plus a masked hint (`b***@gmail.com`).
- Nothing logs codes, tokens or email addresses (errors log the error name and path only).

## Endpoints

`POST /v1/code`, `/v1/verify`, `/v1/refresh`, `/v1/name`, `/v1/email/code`, `/v1/email/confirm`, `/v1/devices`,
`/v1/devices/revoke`, `/v1/signout`, `/v1/signout-all`, `GET /health`.

## Provisioning (ThinkCore)

Runs on the existing ThinkCore Cloudflare account (Workers Paid already covers Email Sending; no new cost).

```
npx wrangler d1 create xenia-accounts            # done: id ae315c53-... is in wrangler.jsonc
npx wrangler d1 migrations apply xenia-accounts --remote
openssl rand -hex 32 | npx wrangler secret put EMAIL_PEPPER
openssl rand -hex 32 > ticket.key && npx wrangler secret put TICKET_KEY < ticket.key
npx wrangler deploy                              # https://xenia-accounts.knechtel.workers.dev
```

Then copy the same `ticket.key` to the game server: `/opt/xenia/secrets/ticket.key`, owner `xenia`, mode 600
(see the private server scripts), and delete the local copy.

The game reads the service address from `Config/DefaultGame.ini` `[/Script/Xenia.Account] ApiHost` (override with
`-XeniaAccountsApi=`).

## Local test

```
cp .dev.vars.example .dev.vars    # local-only values, MAIL_MODE=dev returns the code in the response on localhost
npx wrangler d1 migrations apply xenia-accounts --local
npx wrangler dev --port 8799 &
node test/flow.mjs               # 18 checks
```
