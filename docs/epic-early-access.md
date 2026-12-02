# Xenia on the Epic Games Store: Early Access readiness

Last checked against Epic's developer docs on 2 Dec 2026 (dev.epicgames.com/docs/epic-games-store).
Status key: [x] done, [~] partly, [ ] left, [B] needs Brock (money, account, legal or a decision).
Epic changes these pages; re-read the linked page before each step.

## 1. Plain summary
- Any developer can self-publish. The path: Developer Portal account -> organization set to Enterprise -> create product ->
  pay the $100 submission fee -> trader/tax/payout checks -> finish store page + offer + FAQ + age rating -> upload build
  (BuildPatch Tool) -> push to Stage -> Submit for Review -> Live.
- Early Access is a toggle on the offer plus a required FAQ page. There is no separate Early Access program to apply to.
- Money: the $100 per-product fee is the only Epic cost. Everything else (Developer Portal, BuildPatch Tool, IARC rating,
  Epic Online Services) is free. Unreal Engine is royalty-free for a free game.
- Longest waits: onboarding admin (tax/trader/payout) up to 2 weeks; Epic's multiplayer test wants the build 4 weeks before
  launch; final review 3 to 5 business days.

## 2. Requirements checklist

### A. Account and legal (all [B])
| # | Requirement | Source | Status |
|---|---|---|---|
| A1 | Portal user is 18 or older (needed to use publishing tools and sign agreements) | Store requirements overview, Access Requirements | [B] Brock confirms |
| A2 | Epic account + Developer Portal organization; type set to **Enterprise** (even for one person; the owner signs as legal signatory) | Manage Your Organization | [B] Brock creates |
| A3 | Accept Epic Games Store Distribution Agreement (required); Email Sharing Rider and Achievements agreement (recommended) | Onboarding step | [B] |
| A4 | Pay **$100 USD submission fee per product** (non-refundable; recouped from payouts only after the product earns $1,000 from Epic purchases, so a free game never recoups it) | Manage Your Organization > Submission Fee | [B] needs Brock's yes |
| A5 | Preliminary product questionnaire (non-binding) | Onboarding | [B] |
| A6 | Trader verification, tax profile (W-9 for a US person, W-8BEN otherwise) and an activated payout account, even for a free game (up to 2 weeks; admin part up to 10 business days) | Onboarding, Part B | [B] bank + tax details are Brock's only |
| A7 | Product name chosen carefully: it becomes the store URL and reportedly cannot be changed (third-party report, verify in the portal) | Third-party guide | [B] decide "Xenia" is final and not taken |

### B. Store settings and ratings
| # | Requirement | Status |
|---|---|---|
| B1 | Age rating: Epic does not require IARC but strongly recommends it (free questionnaire in the portal). A rating is required to sell in Australia, Brazil, Germany, Indonesia, Russia, Saudi Arabia, Taiwan; South Korea needs a GRAC rating (IARC route works for non-mature games) even for Early Access | [ ] fill in the IARC questionnaire (Brock or me with Brock's answers). Expect a Teen / PEGI 12 style result: cartoonish sci-fi shooting of alien creatures, no blood, no human enemies, no purchases |
| B2 | Store content must not exceed the product's rating; product home page content must not exceed IARC 12 / ESRB Teen; main storefront (offer title + offer images) must be suitable for IARC 7 / E10+ | [ ] keep key art and thumbnails free of gore; screenshots from the build are fine |
| B3 | Legal footer (required); privacy policy link (recommended). Epic suggests a page saying "not currently available" if there is none | [ ] [B] a one-page privacy note: Xenia collects nothing; the only network traffic is the direct connection to the friend you invite. Draft in docs/store-page-draft.md |
| B4 | EULA / Terms of Use link only if the game forces players to accept extra terms before playing | [x] none required, so no in-game EULA screen and no link needed (do not add one) |
| B5 | Declare promotional content (paid ads) if any | [x] none: answer "No" |
| B6 | Choose distribution regions (after ratings) | [ ] [B] |
| B7 | Pricing: a Free offer (Brock's plan) | [B] set in Offers; check the portal shows Free as a price tier |

### C. Early Access specifics (verified at Early Access Program Requirements)
| # | Requirement | Status |
|---|---|---|
| C1 | Turn on the **Early Access Product** toggle on the base offer (adds the Early Access tag and disclaimer) | [ ] at offer setup |
| C2 | FAQ page that answers: What is included in Early Access? What is the current state of the product? Will I have access during the entire Early Access phase? Optional extras: length of EA, update cadence, progress saved between updates, price changes, feedback and bug reports | [~] answers drafted in docs/store-page-draft.md; paste into the portal |

### D. Store page assets (Storefront Media Guide)
| # | Asset | Spec | Required | Status |
|---|---|---|---|---|
| D1 | Product logo | 960 x 540 PNG, max 1 MB | yes | [ ] |
| D2 | Offer images, general: landscape | 2560 x 1440 JPG/PNG | yes | [ ] |
| D3 | Offer images, general: portrait | 1200 x 1600 JPG/PNG | yes | [ ] |
| D4 | Offer images, library: landscape + portrait (can copy the general ones) | same sizes | yes | [ ] |
| D5 | Media carousel, at least one item: image 1920 x 1080, max 4 MB (JPG/PNG/GIF) or video MP4 1920 x 1080, 30 or 60 fps, AAC stereo 48 kHz, max 300 MB, with a legal notice | min 1 (video strongly recommended, put it first) | yes | [ ] build screenshots can be captured by the existing -XeniaDemo run on the laptop; trailer later |
| D6 | About section text (max 10,000 characters, images count toward it) | | yes | [~] draft in docs/store-page-draft.md |
| D7 | Social preview + extra About images | optional | no | [ ] |
| D8 | English only is required; Epic offers free text translation (FR, DE, RU, ES recommended) | | no | [ ] optional |

### E. Technical requirements
| # | Requirement | Status |
|---|---|---|
| E1 | Windows 64-bit Shipping build, uploaded as a binary through the BuildPatch Tool (free CLI from the portal) and attached to an artifact; Epic runs "build testing" (2 to 3 business days) | [~] Shipping packaging works (Xenia-v0.3.zip). Need BPT upload script + an artifact in the portal [B] access keys |
| E2 | **Crossplay**: online multiplayer must work across every PC storefront the game is sold on. If Epic is the only PC store, there is nothing extra to build | [x] if Epic-only (decide before listing on Steam/itch) |
| E3 | Multiplayer products: submit the binary for review **4 weeks before launch** so Epic can test it (SLA 3 to 5 business days per review) | [ ] schedule |
| E4 | Epic Games Store achievements: not needed (a game with fewer than 5 achievements elsewhere is exempt, and Early Access only needs EOS achievements) | [x] n/a, Xenia has none |
| E5 | Content notes with each patch (optional for the first publish; required for major updates) | [ ] reuse GitHub release notes |
| E6 | Optional: Epic Account Services login (brand review 2 to 3 days) and EOS sessions | [ ] see E7 |
| E7 | **Real-world joining**: today friends connect by IP (LAN or Tailscale) and the Windows firewall helper. That is fine for friends, but strangers on the public store will expect "invite via Epic friends" or a session browser. Doing that means Epic Online Services (OnlineSubsystemEOS/EOS P2P), which needs the portal product ids (ProductId, SandboxId, DeploymentId, client id + secret) that only Brock can create | [B] recommended before launch; start after the portal product exists |

### F. Build quality gates (ours)
| # | Item | Status |
|---|---|---|
| F1 | Settings menu: graphics quality, window mode, vsync, sensitivity, volume, key rebinding | [x] written 2 Dec 2026, pending compile/test on the laptop |
| F2 | Crash-safe save (atomic write + backup, auto recovery) | [x] written, pending compile/test |
| F3 | Save tamper seal + server checks of a joining player's stockpile, bag and loot gun (deterrent, see section 4) | [x] written, pending compile/test |
| F4 | Packaged test pass for the exact release build (menu, camp, cave, base, raid, duel, join) | [ ] after compile |
| F5 | Crash reporting / logs players can send: Windows minidumps in Saved/Crashes work out of the box in Shipping; add a "how to send logs" line to the FAQ | [ ] |
| F6 | Gamepad support | [ ] not planned for EA; list as "keyboard and mouse only" |
| F7 | In-game audio mix review and volume defaults | [~] volume slider added |
| F8 | Min/recommended spec measured on a second PC | [ ] see store-page-draft.md estimates |
| F9 | Anti-cheat: not required by Epic; host-trusted world | [x] n/a |

## 3. Suggested order
1. Brock decides: go/no-go on the $100, product name, who signs as owner. (Nothing else costs money.)
2. Brock creates the Developer Portal org (Enterprise), product and pays the fee; starts tax/payout (the 2-week clock).
3. While that runs: assets (D1 to D6), IARC rating, FAQ, privacy page, EOS joining (E7), packaged test pass (F4).
4. Upload build with BPT, push to Stage, Submit for Review (multiplayer review at least 4 weeks ahead of the chosen date).
5. Fix any "issues found", push to Live.
Realistic earliest public Early Access: about 6 weeks after the portal product exists, mostly waiting on admin and the 4-week
multiplayer test window.

## 4. Multiplayer trust model (what is and is not protected)
- World, base, raids, damage, loot rolls, spending and building are decided on the host's PC. A joining player cannot change them.
- A joining player's own profile (stockpile, carried ore, armory, the bag left from last time) lives on that player's PC.
  Before v0.4 the host simply believed what a joining player reported. Now the profile carries a seal made by the game (a keyed
  hash), the joining game sends the data and the seal, and the host recomputes it. A hand-edited save fails the check and joins
  with an empty wallet and stock gun, and says so on screen. Loot guns must also be ones the host issued this session or ones in
  the sealed armory. Profiles from v0.3 (no seal yet) are accepted once with per-tier caps, then sealed on the next save.
- This is a deterrent against save editing, not proof against someone who reverse-engineers the game and its key. Epic does not
  require anti-cheat. A real fix (profile stored on a server) is a post-Early Access item.

## 5. What Brock has to do (nothing here was done on his behalf)
1. Say yes or no to the $100 fee.
2. Create the Epic Developer Portal organization, set it to Enterprise, create the product, pay, accept agreements.
3. Provide tax and payout details and finish trader verification (personal, only he can).
4. Confirm the product name "Xenia" and the Free price.
5. Later: portal access keys for the BuildPatch upload and EOS ids, if we add EOS joining.
Everything else (copy, assets, builds, FAQ text, privacy text) can be prepared in the repo first.

## 6. Sources
- Early Access Program Requirements: dev.epicgames.com/docs/epic-games-store/requirements-guidelines/distribution-requirements/early-access
- Epic Games Store Requirements overview (crossplay, achievements, additional terms, access age)
- Manage Your Organization (Enterprise type, $100 fee text): .../publishing-tools/organization-management/manage-org
- 1. Onboarding, 3. Finalize and Test Configurations, 4. Submit for Final Review: .../get-started/get-started-steps/
- Publishing Service Level Agreement (3-5 business days, 4 weeks for multiplayer): .../get-started/publishing-service-level-agreement
- Storefront Media Guide (asset sizes): .../sales-and-marketing/marketing/storefront-media-guide
- Ratings on the Epic Games Store, Content Requirements, Configure Store Settings
