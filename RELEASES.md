# Releases — Hyrule Masquerade

Published on GameBanana: https://gamebanana.com/mods/744088 (the authoritative download page).

| Platform | Label | Description | GameBanana file | Bytes | SHA-256 |
|---|---|---|---|---|---|
| Lichii | v1.0 | Hyrule Masquerade (Lichii) | [`hyrule_masquerade_v10_lichii_.zip`](https://gamebanana.com/dl/1899678) | 14896 | `ab8c77aa297a77b775dec21a599760dda8ed514f3cd195ed68b5c81b648c8189` |
| Longshot (HSML) | v1.0,re | Hyrule Masquerade (Recomp) | [`hyrule_masquerade_v10_hsml_.zip`](https://gamebanana.com/dl/1900213) | 37661 | `ba3120c95efa9fb8f321a10afe898896b85cc1b2ec758fa18ddb73fd8bf4c721` |

Version 1.1 (not yet published): adds a native Linux `.so` beside the Windows DLL in the HSML package, built and packaged by CI (`.github/workflows/build.yml`); the table above lists the files once they are on GameBanana.

Version 1.2 (not yet published): adds the Quick Toggle + Amiibo variant (its own ZIP, DLL and `.so`, tap D-pad Up for the game's mask on/off, hold for the drawer); CI packs both variants. Standard's behavior is unchanged.

Version 1.3 (not yet published): fixes Standard's two problems on Linux: Y (Mask On/Off) keeps the HUD mask icon, and a pick works like a swap at the Happy Mask Shop, so the shop's shelves keep their masks and the drawer offers what the shop offers. Masquerade now leaves D-pad Up to the game while another Quick Select drawer (R, Armory Sync's L, the boots drawer) is open, so holding Up scrolls them (both variants). In Quick Toggle + Amiibo the drawer's opening cursor tile shows its light brown / blue look from the first frame.

Source correspondence and reproducibility: see `docs/SOURCE_STATUS.md`.

## GitHub preservation releases

Downloads: https://github.com/pixel-sage-mods/hyrule-masquerade/releases

Tags identify the actual platform-specific package version. GameBanana variant labels remain in the release inventory.
See `RELEASE_LICENSES.md` for the current license grant and historical notices, and `MAINTENANCE.md` for maintenance status.
