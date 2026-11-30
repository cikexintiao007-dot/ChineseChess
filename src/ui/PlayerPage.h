// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef PLAYERPAGE_H
#define PLAYERPAGE_H

#include "core/ChessRecord.h"

class QWidget;
struct PlayerProfile;

bool choosePlayerReplay(QWidget *parent, ChessRecord &record, PlayerProfile &signedInPlayer);

#endif
