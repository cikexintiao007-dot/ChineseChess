// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef PLAYERPAGE_H
#define PLAYERPAGE_H

#include "core/ChessRecord.h"

class QWidget;
struct PlayerProfile;

enum class PlayerPageAction { Closed, Replay, StartRatedMatch };

PlayerPageAction showPlayerRanking(QWidget *parent, ChessRecord &record, PlayerProfile &signedInPlayer);
PlayerPageAction showPlayerStats(QWidget *parent, ChessRecord &record, const PlayerProfile &signedInPlayer);

#endif
