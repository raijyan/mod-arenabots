/*
 * Copyright (C) 2016+ AzerothCore <www.azerothcore.org>, released under GNU AGPL v3 license: https://github.com/azerothcore/azerothcore-wotlk/blob/master/LICENSE-AGPL3
 */

#ifndef MOD_ARENABOTS_ARENABOTSBRIDGE_H
#define MOD_ARENABOTS_ARENABOTSBRIDGE_H

/*
 * GATE 5 — the quarantined mod-playerbots shims. harness/ is the ONLY
 * directory allowed to include mod-playerbots headers (design doc §3:
 * playerbots is hooks-only — spawning, sessions, forced login; nothing above
 * the hook layer). Everything the rest of the module needs from playerbots
 * goes through these declarations, so the dependency surface stays
 * greppable and one-directory wide. ArenaBotsDrill refactors onto this at
 * gate 5; the match-lifecycle handoff (suspend/resume playerbots AI) lands
 * with it.
 */

#include "ObjectGuid.h"

class Player;

namespace Arenabots::Bridge
{

// Force-login an offline character as a bot (re-entry safe; the caller
// retries until the character lands in world).
bool ForceLogin(ObjectGuid guid, uint32 masterAccountId);

// Is this player a playerbots-managed bot (vs a real client)?
bool IsManagedBot(Player* player);

// GATE 5 — the hard AI handoff (.playerbots disable / .arenabots enable):
// stop/resume the playerbots AI update for a bot while ArenaBrain owns it.
void SuspendPlayerbotAi(Player* bot);
void ResumePlayerbotAi(Player* bot);

} // namespace Arenabots::Bridge

#endif // MOD_ARENABOTS_ARENABOTSBRIDGE_H
