-- Xenia player accounts: passwordless email codes, refresh tokens per device. No passwords, no plain emails, no plain tokens.
CREATE TABLE accounts (
  id TEXT PRIMARY KEY,                 -- random hex; the game server keys bases, gear and progress on it
  email_hash TEXT NOT NULL UNIQUE,     -- SHA-256(pepper | lowercased email)
  email_hint TEXT NOT NULL,            -- masked address for the Account page, e.g. b***@gmail.com
  name TEXT NOT NULL,
  name_key TEXT NOT NULL UNIQUE,       -- lowercased name (names are unique)
  created INTEGER NOT NULL
);
CREATE TABLE codes (                   -- one live code per (purpose, email)
  k TEXT PRIMARY KEY,                  -- purpose | email_hash
  code_hash TEXT NOT NULL,             -- SHA-256(k | code)
  account_id TEXT,                     -- change_email: who asked
  expires INTEGER NOT NULL,
  attempts INTEGER NOT NULL DEFAULT 0
);
CREATE TABLE devices (
  id TEXT PRIMARY KEY,
  account_id TEXT NOT NULL,
  token_hash TEXT NOT NULL UNIQUE,     -- SHA-256 of the refresh token; the token only lives on the player's PC
  label TEXT NOT NULL,
  created INTEGER NOT NULL,
  last_seen INTEGER NOT NULL,
  expires INTEGER NOT NULL
);
CREATE INDEX devices_account ON devices(account_id);
CREATE TABLE rate (k TEXT PRIMARY KEY, n INTEGER NOT NULL, reset INTEGER NOT NULL);
