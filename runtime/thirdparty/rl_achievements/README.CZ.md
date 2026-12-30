# Recomp Achievements

The library a port uses to tell RecompLauncher which achievements were earned. From
https://github.com/elripalda/RecompAchievements, commit `c7bea5445a337c4c394e7c222a2f777258717839`
(2026-12-30), unchanged. Recomp Achievements License 1.1 (`LICENSE.txt`), free for any game.

Left out: the tests, the samples, and what only its RetroAchievements part needs (`rl_ra_http.c` and
rcheevos' `api`, `client` and `hash`). That part is off here, so `rl_ra.c` is a set of empty calls.
It carries rcheevos and cJSON (both MIT, their licences beside them); its core needs both to build.

Only `host/recomp_achievements.cpp` includes it.
