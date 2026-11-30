// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2019-2026 XMuli & Contributors
// SPDX-GitHub: https://github.com/XMuli/ChineseChess
// SPDX-Author: XMuli <xmulitech@gmail.com>

#ifndef CHOOSEMAINWINDOW_H
#define CHOOSEMAINWINDOW_H

#include <QWidget>
#include "ChessBoard.h"
#include "game/MachineGame.h"
#include "game/PlayerProfiles.h"
#include "game/PuzzleGame.h"

enum class PlayerPageAction;

class ChooseMainWindow : public QDialog
{
    Q_OBJECT
public:
    explicit ChooseMainWindow(QWidget *parent = nullptr, const PlayerProfile &player = {});
    virtual ~ChooseMainWindow() = default;

private:
    void paintEvent(QPaintEvent* event) override;
    void openGame(ChessBoard *game);
    void openMatch(const ChessRecord &record, const QString &title, const QString &sessionId = {});
    void openPlayerPageResult(PlayerPageAction action, const ChessRecord &record);
    void refreshContinue();
    void refreshAccount();
    QPixmap m_sceneCache;
    QPushButton* m_buttons[4];
    QPushButton *m_continueButton = nullptr;
    QPushButton *m_accountName = nullptr;
    QPushButton *m_accountButton = nullptr;
    PlayerProfile m_player;
};

#endif // CHOOSEMAINWINDOW_H
