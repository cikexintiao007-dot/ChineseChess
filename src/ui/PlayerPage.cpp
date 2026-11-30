// SPDX-License-Identifier: GPL-3.0-or-later
#include "PlayerPage.h"
#include "GamePages.h"
#include "game/PlayerProfiles.h"
#include <QAbstractItemView>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QFrame>
#include <QGridLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QPushButton>
#include <QResizeEvent>
#include <QSignalBlocker>
#include <QTabWidget>
#include <QTableWidget>
#include <QVBoxLayout>
#include <algorithm>
#include <array>

namespace {
struct RankingExample
{
    QVector<PlayerProfile> profiles;
    QVector<PlayerMatch> matches;
    QVector<ChessRecord> records;
};

RankingExample makeRankingExample()
{
    RankingExample example;
    const QStringList names{QStringLiteral("松风"), QStringLiteral("云杉"), QStringLiteral("竹影"),
        QStringLiteral("鹤鸣"), QStringLiteral("青岚"), QStringLiteral("望舒")};
    const auto avatars = PlayerProfiles::avatars();
    for (int index = 0; index < names.size(); ++index) {
        example.profiles.append(PlayerProfile{QStringLiteral("example-%1").arg(index), names[index], avatars[index]});
    }

    struct Result { int red; int black; int outcome; };
    const std::array<Result, 12> results{{
        {0, 1, 1}, {1, 0, 3}, {0, 2, 1}, {3, 0, 2}, {1, 2, 1}, {1, 3, 1},
        {1, 4, 3}, {2, 4, 1}, {5, 2, 2}, {3, 5, 1}, {4, 5, 1}, {4, 3, 3}
    }};
    const std::array<QVector<RecordedMove>, 2> openings{{
        {{25, -1, 7, 4}, {1, -1, 2, 2}, {17, -1, 7, 6}, {7, -1, 2, 6}, {16, -1, 9, 7},
            {0, -1, 0, 1}, {31, -1, 5, 0}, {15, -1, 4, 8}, {23, -1, 7, 2}, {9, -1, 2, 0}},
        {{26, -1, 7, 4}, {7, -1, 2, 6}, {23, -1, 7, 2}, {1, -1, 2, 2}, {24, -1, 9, 1},
            {8, -1, 0, 7}, {27, -1, 5, 8}, {11, -1, 4, 0}, {17, -1, 7, 6}, {10, -1, 2, 8}}
    }};
    const QStringList reasons{QStringLiteral("黑方认输"), QStringLiteral("红方认输"), QStringLiteral("双方同意和棋")};
    const QDateTime mostRecent(QDate(2026, 11, 28), QTime(19, 30));
    for (int index = 0; index < int(results.size()); ++index) {
        const auto result = results[index];
        const auto &red = example.profiles[result.red];
        const auto &black = example.profiles[result.black];
        example.matches.append(PlayerMatch{{}, mostRecent.addSecs(-index * 1800), red.id, black.id, result.outcome});
        ChessRecord record;
        record.mode = QStringLiteral("示例对局");
        record.redRole = red.name;
        record.blackRole = black.name;
        record.outcome = result.outcome;
        record.reason = reasons[result.outcome - 1];
        const int moveCount = 5 + 2 * (index % 3) + (result.outcome == 1 ? 0 : 1);
        record.moves = openings[index % openings.size()].mid(0, moveCount);
        record.seconds = 18 * moveCount;
        example.records.append(record);
    }
    return example;
}

class ElidedLabel : public QLabel
{
public:
    explicit ElidedLabel(QWidget *parent) : QLabel(parent)
    {
        setTextFormat(Qt::PlainText);
        setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    }

    void setCaption(const QString &caption)
    {
        m_caption = caption;
        setAccessibleName(m_caption);
        setToolTip(QStringLiteral("<qt>%1</qt>").arg(m_caption.toHtmlEscaped()));
        updateText();
    }

protected:
    void resizeEvent(QResizeEvent *event) override
    {
        QLabel::resizeEvent(event);
        updateText();
    }

private:
    void updateText()
    {
        setText(fontMetrics().elidedText(m_caption, Qt::ElideRight, contentsRect().width()));
    }

    QString m_caption;
};

struct PodiumPlace
{
    ElidedLabel *name;
    QLabel *score;
};

PodiumPlace addPodiumPlace(QGridLayout *stageLayout, QFrame *stage, int rank)
{
    const std::array<int, 3> columns{1, 0, 2};
    const std::array<int, 3> medalSizes{36, 30, 28};
    const std::array<int, 3> stepPadding{8, 5, 3};
    const int index = rank - 1;
    auto *column = new QWidget(stage);
    auto *columnLayout = new QVBoxLayout(column);
    columnLayout->setContentsMargins(0, 0, 0, 0);
    columnLayout->setSpacing(4);
    columnLayout->addStretch();

    auto *medal = new QLabel(QString::number(rank), column);
    medal->setObjectName(QStringLiteral("playerPodiumMedal"));
    medal->setProperty("rank", rank);
    medal->setAccessibleName(QStringLiteral("第 %1 名").arg(rank));
    medal->setAlignment(Qt::AlignCenter);
    medal->setFixedSize(medalSizes[index], medalSizes[index]);
    columnLayout->addWidget(medal, 0, Qt::AlignHCenter);

    auto *step = new QFrame(column);
    step->setObjectName(QStringLiteral("playerPodiumStep"));
    step->setProperty("rank", rank);
    auto *stepLayout = new QVBoxLayout(step);
    stepLayout->setContentsMargins(8, stepPadding[index], 8, stepPadding[index]);
    stepLayout->setSpacing(3);
    auto *name = new ElidedLabel(step);
    name->setObjectName(QStringLiteral("playerPodiumName"));
    name->setAlignment(Qt::AlignCenter);
    auto *score = new QLabel(step);
    score->setObjectName(QStringLiteral("playerPodiumScore"));
    score->setAlignment(Qt::AlignCenter);
    stepLayout->addWidget(name);
    stepLayout->addWidget(score);
    columnLayout->addWidget(step);
    stageLayout->addWidget(column, 0, columns[index]);
    stageLayout->setColumnStretch(columns[index], 1);
    return {name, score};
}

bool editProfile(QWidget *parent, PlayerProfile &profile, const QString &signedInId, const QString &title = {})
{
    QDialog dialog(parent);
    dialog.setObjectName(QStringLiteral("playerEditPage"));
    dialog.setWindowTitle(!title.isEmpty() ? title : profile.id.isEmpty() ? QStringLiteral("新建玩家") : QStringLiteral("编辑玩家"));
    dialog.setMinimumWidth(350);
    auto *layout = new QVBoxLayout(&dialog);
    auto *form = new QFormLayout;
    auto *name = new QLineEdit(profile.name, &dialog);
    name->setObjectName(QStringLiteral("playerNickname"));
    name->setMaxLength(24);
    auto *avatar = new QComboBox(&dialog);
    avatar->setObjectName(QStringLiteral("playerAvatar"));
    avatar->addItems(PlayerProfiles::avatars());
    if (!profile.avatar.isEmpty()) avatar->setCurrentText(profile.avatar);
    form->addRow(QStringLiteral("昵称"), name);
    form->addRow(QStringLiteral("棋子头像"), avatar);
    layout->addLayout(form);
    auto *notice = new QLabel(&dialog);
    notice->setWordWrap(true);
    notice->hide();
    layout->addWidget(notice);
    auto *actions = new QDialogButtonBox(&dialog);
    auto *save = actions->addButton(QStringLiteral("保存"), QDialogButtonBox::AcceptRole);
    save->setObjectName(QStringLiteral("playerSaveButton"));
    actions->addButton(QStringLiteral("取消"), QDialogButtonBox::RejectRole);
    layout->addWidget(actions);
    QObject::connect(actions, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    QObject::connect(actions, &QDialogButtonBox::accepted, &dialog, [&] {
        PlayerProfile candidate{profile.id, name->text(), avatar->currentText()};
        QString error;
        if (PlayerProfiles::save(candidate, &error, signedInId)) {
            profile = candidate;
            dialog.accept();
        } else {
            notice->setText(error);
            notice->show();
            name->setFocus();
        }
    });
    name->setFocus();
    return dialog.exec() == QDialog::Accepted;
}

bool configureRatedMatch(QWidget *parent, ChessRecord &record, const PlayerProfile &account)
{
    QVector<PlayerProfile> profiles;
    QString error;
    if (!PlayerProfiles::load(profiles, &error)) {
        QMessageBox::warning(parent, QStringLiteral("无法读取玩家档案"), error);
        return false;
    }
    if (std::none_of(profiles.cbegin(), profiles.cend(), [&](const auto &profile) { return profile.id == account.id; })) {
        QMessageBox::warning(parent, QStringLiteral("无法开始计分对局"), QStringLiteral("找不到当前账号的玩家档案。"));
        return false;
    }
    if (profiles.size() < 2) {
        PlayerProfile opponent;
        if (!editProfile(parent, opponent, account.id, QStringLiteral("新建对手档案"))) return false;
    }
    return configureMatch(parent, false, record, account.id, true);
}
}

PlayerPageAction showPlayerStats(QWidget *parent, ChessRecord &record, const PlayerProfile &signedInPlayer)
{
    if (signedInPlayer.id.isEmpty()) return PlayerPageAction::Closed;
    QDialog dialog(parent);
    dialog.setObjectName(QStringLiteral("playerStatsPage"));
    dialog.setWindowTitle(QStringLiteral("我的战绩"));
    auto *layout = new QVBoxLayout(&dialog);
    layout->setContentsMargins(14, 12, 14, 12);
    layout->setSpacing(8);

    QVector<PlayerProfile> profiles;
    QString error;
    const bool loaded = PlayerProfiles::load(profiles, &error);
    const auto matches = PlayerProfiles::ratedMatches(profiles);
    const auto standings = PlayerProfiles::standings(profiles, matches);
    const auto standing = std::find_if(standings.cbegin(), standings.cend(),
        [&](const auto &entry) { return entry.profile.id == signedInPlayer.id; });
    const bool hasProfile = loaded && standing != standings.cend();
    const PlayerStanding stats = hasProfile ? *standing : PlayerStanding{signedInPlayer};
    const QString dash = QStringLiteral("—");

    auto *name = new ElidedLabel(&dialog);
    name->setObjectName(QStringLiteral("playerStatsName"));
    name->setAlignment(Qt::AlignLeft | Qt::AlignVCenter);
    name->setCaption(stats.profile.displayName());
    layout->addWidget(name);
    auto *metrics = new QFrame(&dialog);
    metrics->setObjectName(QStringLiteral("playerStatsMetrics"));
    auto *metricLayout = new QGridLayout(metrics);
    metricLayout->setContentsMargins(8, 8, 8, 8);
    metricLayout->setHorizontalSpacing(8);
    metricLayout->setVerticalSpacing(2);
    const QStringList labels{QStringLiteral("本机排名"), QStringLiteral("积分"), QStringLiteral("胜率"), QStringLiteral("胜 / 和 / 负")};
    const QStringList values{stats.rank ? QString::number(stats.rank) : dash, QString::number(stats.points()),
        stats.games() ? QStringLiteral("%1%").arg(qRound(100.0 * stats.wins / stats.games())) : dash,
        QStringLiteral("%1 / %2 / %3").arg(stats.wins).arg(stats.draws).arg(stats.losses)};
    const char *valueNames[]{"playerStatsRank", "playerStatsPoints", "playerStatsWinRate", "playerStatsOutcomes"};
    for (int column = 0; column < labels.size(); ++column) {
        auto *label = new QLabel(labels[column], metrics);
        label->setObjectName(QStringLiteral("playerStatsMetricLabel"));
        auto *value = new QLabel(values[column], metrics);
        value->setObjectName(QString::fromLatin1(valueNames[column]));
        metricLayout->addWidget(label, 0, column, Qt::AlignHCenter);
        metricLayout->addWidget(value, 1, column, Qt::AlignHCenter);
        metricLayout->setColumnStretch(column, 1);
    }
    layout->addWidget(metrics);

    auto *heading = new QLabel(QStringLiteral("最近 5 场计分对局"), &dialog);
    heading->setObjectName(QStringLiteral("playerStatsRecentTitle"));
    layout->addWidget(heading);
    auto *recent = new QListWidget(&dialog);
    recent->setObjectName(QStringLiteral("playerStatsRecent"));
    recent->setAccessibleName(heading->text());
    layout->addWidget(recent, 1);
    for (const auto &match : matches) {
        const bool red = match.redId == signedInPlayer.id;
        if (!red && match.blackId != signedInPlayer.id) continue;
        const auto &opponentId = red ? match.blackId : match.redId;
        const auto opponent = std::find_if(profiles.cbegin(), profiles.cend(), [&](const auto &profile) {
            return profile.id == opponentId;
        });
        const QString outcome = match.outcome == 3 ? QStringLiteral("和")
            : (match.outcome == 1) == red ? QStringLiteral("胜") : QStringLiteral("负");
        const QString opponentName = opponent != profiles.cend() ? opponent->name : QStringLiteral("玩家");
        auto *item = new QListWidgetItem(QStringLiteral("%1  ·  对阵 %2  ·  执%3  ·  %4")
            .arg(match.finishedAt.toString(QStringLiteral("MM-dd HH:mm")), opponentName,
                red ? QStringLiteral("红") : QStringLiteral("黑"), outcome), recent);
        item->setToolTip(item->text().toHtmlEscaped());
        item->setData(Qt::UserRole, match.path);
        if (recent->count() == 5) break;
    }
    const bool hasMatches = recent->count() > 0;
    heading->setVisible(hasMatches);
    recent->setVisible(hasMatches);
    if (hasMatches) recent->setCurrentRow(0);

    auto *notice = new QLabel(&dialog);
    notice->setObjectName(QStringLiteral("playerStatsNotice"));
    notice->setTextFormat(Qt::PlainText);
    notice->setWordWrap(true);
    if (!loaded) notice->setText(error);
    else if (!hasProfile) notice->setText(QStringLiteral("找不到当前账号的玩家档案。"));
    else if (!hasMatches) notice->setText(profiles.size() < 2
        ? QStringLiteral("先新建一位对手。双方使用不同档案完成一局后，战绩会显示在这里。")
        : QStringLiteral("完成一场使用双方档案的本地双人对局，即可上榜。"));
    notice->setVisible(!notice->text().isEmpty());
    layout->addWidget(notice);

    auto *actions = new QHBoxLayout;
    auto *start = new QPushButton(profiles.size() < 2 ? QStringLiteral("添加对手并开局") : QStringLiteral("开始计分对局"), &dialog);
    start->setObjectName(QStringLiteral("playerStatsStart"));
    start->setEnabled(hasProfile);
    auto *replay = new QPushButton(QStringLiteral("复盘选中对局"), &dialog);
    replay->setObjectName(QStringLiteral("playerStatsReplay"));
    replay->setVisible(hasMatches);
    auto *close = new QPushButton(QStringLiteral("返回大厅"), &dialog);
    actions->addWidget(start);
    actions->addStretch();
    actions->addWidget(replay);
    actions->addWidget(close);
    layout->addLayout(actions);
    QObject::connect(start, &QPushButton::clicked, &dialog, [&] {
        if (configureRatedMatch(&dialog, record, signedInPlayer)) {
            dialog.done(int(PlayerPageAction::StartRatedMatch));
        } else if (PlayerProfiles::load(profiles) && profiles.size() > 1) {
            start->setText(QStringLiteral("开始计分对局"));
            if (!hasMatches) notice->setText(QStringLiteral("完成一场使用双方档案的本地双人对局，即可上榜。"));
        }
    });
    QObject::connect(close, &QPushButton::clicked, &dialog, &QDialog::reject);
    const auto openMatch = [&] {
        if (!recent->currentItem()) return;
        QString loadError;
        if (ChessRecord::load(recent->currentItem()->data(Qt::UserRole).toString(), record, &loadError)) dialog.accept();
        else {
            notice->setText(loadError);
            notice->show();
        }
    };
    QObject::connect(replay, &QPushButton::clicked, &dialog, openMatch);
    QObject::connect(recent, &QListWidget::itemDoubleClicked, &dialog, openMatch);
    dialog.resize(460, hasMatches ? 338 : 205);
    if (hasMatches) recent->setFocus();
    return static_cast<PlayerPageAction>(dialog.exec());
}

PlayerPageAction showPlayerRanking(QWidget *parent, ChessRecord &record, PlayerProfile &signedInPlayer)
{
    QDialog dialog(parent);
    dialog.setObjectName(QStringLiteral("playerProfilesPage"));
    dialog.setWindowTitle(QStringLiteral("玩家与排行"));
    dialog.resize(620, 460);
    auto *layout = new QVBoxLayout(&dialog);
    auto *tabs = new QTabWidget(&dialog);
    tabs->setObjectName(QStringLiteral("playerTabs"));
    layout->addWidget(tabs);
    auto *ranking = new QWidget(tabs);
    auto *rankLayout = new QVBoxLayout(ranking);
    rankLayout->setContentsMargins(10, 8, 10, 8);
    rankLayout->setSpacing(8);
    auto *stage = new QFrame(ranking);
    stage->setObjectName(QStringLiteral("playerPodium"));
    stage->setAccessibleName(QStringLiteral("积分榜领奖台"));
    auto *stageLayout = new QGridLayout(stage);
    stageLayout->setContentsMargins(12, 6, 12, 6);
    stageLayout->setSpacing(8);
    const std::array<PodiumPlace, 3> podium{
        addPodiumPlace(stageLayout, stage, 1), addPodiumPlace(stageLayout, stage, 2), addPodiumPlace(stageLayout, stage, 3)};
    rankLayout->addWidget(stage);
    auto *table = new QTableWidget(0, 7, ranking);
    table->setObjectName(QStringLiteral("playerStandings"));
    table->setHorizontalHeaderLabels({QStringLiteral("排名"), QStringLiteral("玩家"), QStringLiteral("积分"),
        QStringLiteral("胜"), QStringLiteral("和"), QStringLiteral("负"), QStringLiteral("场次")});
    table->horizontalHeaderItem(1)->setTextAlignment(Qt::AlignVCenter | Qt::AlignLeft);
    table->setSelectionBehavior(QAbstractItemView::SelectRows);
    table->setSelectionMode(QAbstractItemView::SingleSelection);
    table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    table->setAlternatingRowColors(true);
    table->setShowGrid(false);
    table->verticalHeader()->hide();
    table->verticalHeader()->setDefaultSectionSize(qMax(26, table->fontMetrics().height() + 7));
    table->horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
    table->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Stretch);
    rankLayout->addWidget(table, 1);
    auto *notice = new QLabel(ranking);
    notice->setObjectName(QStringLiteral("playerRankNotice"));
    notice->setWordWrap(true);
    notice->setToolTip(QStringLiteral("本地双人对局双方须使用玩家档案，且至少走一步，结束后才计分。"));
    auto *rankNotice = new QHBoxLayout;
    auto *startRated = new QPushButton(QStringLiteral("开始计分对局"), ranking);
    startRated->setObjectName(QStringLiteral("playerRankStart"));
    startRated->setAutoDefault(false);
    startRated->hide();
    rankNotice->addWidget(notice, 1);
    rankNotice->addWidget(startRated);
    rankLayout->addLayout(rankNotice);
    auto *rankActions = new QHBoxLayout;
    auto *add = new QPushButton(QStringLiteral("新建玩家"), ranking);
    add->setObjectName(QStringLiteral("playerAddButton"));
    auto *edit = new QPushButton(QStringLiteral("编辑档案"), ranking);
    edit->setObjectName(QStringLiteral("playerEditButton"));
    auto *headToHead = new QPushButton(QStringLiteral("查看交手"), ranking);
    headToHead->setObjectName(QStringLiteral("playerHeadToHeadButton"));
    auto *locate = new QPushButton(QStringLiteral("定位到我"), ranking);
    locate->setObjectName(QStringLiteral("playerRankLocate"));
    locate->setVisible(!signedInPlayer.id.isEmpty());
    rankActions->addWidget(add);
    rankActions->addWidget(edit);
    rankActions->addWidget(headToHead);
    rankActions->addStretch();
    rankActions->addWidget(locate);
    rankLayout->addLayout(rankActions);
    tabs->addTab(ranking, QStringLiteral("本机积分榜"));

    auto *history = new QWidget(tabs);
    auto *historyLayout = new QVBoxLayout(history);
    historyLayout->setContentsMargins(10, 8, 10, 8);
    historyLayout->setSpacing(8);
    auto *filters = new QHBoxLayout;
    auto *player = new QComboBox(history);
    player->setObjectName(QStringLiteral("headToHeadPlayer"));
    auto *opponent = new QComboBox(history);
    opponent->setObjectName(QStringLiteral("headToHeadOpponent"));
    auto *playerLabel = new QLabel(QStringLiteral("棋手"), history);
    auto *opponentLabel = new QLabel(QStringLiteral("对手"), history);
    playerLabel->setBuddy(player);
    opponentLabel->setBuddy(opponent);
    for (auto *filter : {player, opponent}) {
        filter->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
        filter->setMinimumContentsLength(8);
    }
    filters->addWidget(playerLabel);
    filters->addWidget(player, 1);
    filters->addSpacing(8);
    filters->addWidget(opponentLabel);
    filters->addWidget(opponent, 1);
    historyLayout->addLayout(filters);
    auto *summary = new QLabel(history);
    summary->setObjectName(QStringLiteral("headToHeadSummary"));
    summary->setWordWrap(true);
    historyLayout->addWidget(summary);
    auto *games = new QListWidget(history);
    games->setObjectName(QStringLiteral("headToHeadMatches"));
    games->setAccessibleName(QStringLiteral("交手棋谱"));
    historyLayout->addWidget(games);
    auto *replay = new QPushButton(QStringLiteral("复盘选中对局"), history);
    replay->setObjectName(QStringLiteral("headToHeadReplay"));
    historyLayout->addWidget(replay, 0, Qt::AlignRight);
    tabs->addTab(history, QStringLiteral("交手记录"));
    auto *pageActions = new QWidget(tabs);
    auto *pageActionsLayout = new QHBoxLayout(pageActions);
    pageActionsLayout->setContentsMargins(0, 0, 0, 0);
    pageActionsLayout->setSpacing(6);
    auto *source = new QPushButton(pageActions);
    source->setObjectName(QStringLiteral("playerSourceButton"));
    source->setAutoDefault(false);
    auto *close = new QPushButton(QStringLiteral("返回大厅"), pageActions);
    close->setObjectName(QStringLiteral("playerPageBack"));
    QObject::connect(close, &QPushButton::clicked, &dialog, &QDialog::reject);
    pageActionsLayout->addWidget(source);
    pageActionsLayout->addWidget(close);
    tabs->setCornerWidget(pageActions, Qt::TopRightCorner);

    const auto example = makeRankingExample();
    QVector<PlayerProfile> localProfiles;
    QString loadError;
    bool loaded = PlayerProfiles::load(localProfiles, &loadError);
    auto localMatches = PlayerProfiles::ratedMatches(localProfiles);
    bool showingExample = loaded && localMatches.isEmpty();
    QVector<PlayerProfile> profiles;
    QVector<PlayerMatch> matches;
    QVector<PlayerStanding> standings;
    const auto refreshEdit = [&] {
        const int row = table->currentRow();
        if (showingExample || row < 0 || row >= standings.size()) {
            edit->setEnabled(false);
            edit->setToolTip(showingExample ? QStringLiteral("切回本机后可编辑玩家档案。") : QString());
            return;
        }
        const auto &selected = standings.at(row).profile;
        const bool canEdit = !selected.registered || selected.id == signedInPlayer.id;
        edit->setEnabled(canEdit);
        edit->setToolTip(canEdit ? QString() : QStringLiteral("请登录对应账号后再编辑档案。"));
    };
    const auto refreshHistory = [&] {
        games->clear();
        replay->setEnabled(false);
        const QString playerId = player->currentData().toString();
        const QString opponentId = opponent->currentData().toString();
        if (playerId.isEmpty() || opponentId.isEmpty()) {
            summary->setText(QStringLiteral("新建两位玩家并完成一场计分对局，即可查看交手记录。"));
            return;
        }
        int wins = 0, draws = 0, losses = 0;
        for (int index = 0; index < matches.size(); ++index) {
            const auto &match = matches[index];
            const bool red = match.redId == playerId && match.blackId == opponentId;
            if (!red && !(match.blackId == playerId && match.redId == opponentId)) continue;
            QString result;
            if (match.outcome == 3) {
                ++draws;
                result = QStringLiteral("和");
            } else if ((match.outcome == 1) == red) {
                ++wins;
                result = QStringLiteral("胜");
            } else {
                ++losses;
                result = QStringLiteral("负");
            }
            auto *item = new QListWidgetItem(QStringLiteral("%1  ·  执%2  ·  %3")
                .arg(match.finishedAt.toString(QStringLiteral("yyyy-MM-dd HH:mm")),
                     red ? QStringLiteral("红") : QStringLiteral("黑"), result), games);
            item->setData(Qt::UserRole, index);
        }
        summary->setText(games->count() ? QStringLiteral("%1 场交手  ·  %2 胜  ·  %3 和  ·  %4 负")
            .arg(games->count()).arg(wins).arg(draws).arg(losses) : QStringLiteral("两位棋手暂无计分交手。"));
        if (games->count()) games->setCurrentRow(0);
    };
    const auto refreshOpponents = [&] {
        const QString previous = opponent->currentData().toString();
        const QString playerId = player->currentData().toString();
        {
            const QSignalBlocker blocked(opponent);
            opponent->clear();
            for (const auto &entry : profiles)
                if (entry.id != playerId)
                    opponent->addItem(entry.displayName(), entry.id);
            int index = opponent->findData(previous);
            if (index < 0) {
                for (const auto &match : matches) {
                    if (match.redId == playerId) index = opponent->findData(match.blackId);
                    else if (match.blackId == playerId) index = opponent->findData(match.redId);
                    if (index >= 0) break;
                }
            }
            if (index >= 0) opponent->setCurrentIndex(index);
        }
        refreshHistory();
    };
    const auto refreshRanking = [&](const QString &selection) {
        profiles = showingExample ? example.profiles : localProfiles;
        matches = showingExample ? example.matches : localMatches;
        source->setText(showingExample ? QStringLiteral("切回本机") : QStringLiteral("查看示例"));
        tabs->setTabText(0, showingExample ? QStringLiteral("示例积分榜") : QStringLiteral("本机积分榜"));
        tabs->setTabText(1, showingExample ? QStringLiteral("示例交手") : QStringLiteral("交手记录"));
        startRated->hide();
        standings = PlayerProfiles::standings(profiles, matches);
        table->setRowCount(standings.size());
        std::array<QStringList, 3> podiumNames;
        std::array<int, 3> podiumPoints{};
        int selected = 0;
        for (int row = 0; row < standings.size(); ++row) {
            const auto &entry = standings[row];
            if (entry.rank > 0 && entry.rank <= int(podium.size())) {
                podiumNames[entry.rank - 1].append(entry.profile.name);
                podiumPoints[entry.rank - 1] = entry.points();
            }
            const bool isCurrentPlayer = !showingExample && entry.profile.id == signedInPlayer.id;
            const QString playerName = entry.profile.displayName() + (isCurrentPlayer ? QStringLiteral("（你）") : QString());
            const QStringList columns{entry.rank ? QString::number(entry.rank) : QStringLiteral("—"),
                playerName, QString::number(entry.points()), QString::number(entry.wins),
                QString::number(entry.draws), QString::number(entry.losses), QString::number(entry.games())};
            for (int col = 0; col < columns.size(); ++col) {
                auto *item = new QTableWidgetItem(columns[col]);
                if (col != 1) item->setTextAlignment(Qt::AlignCenter);
                table->setItem(row, col, item);
            }
            if (entry.profile.id == selection) selected = row;
        }
        for (size_t index = 0; index < podium.size(); ++index) {
            const auto &names = podiumNames[index];
            podium[index].name->setCaption(names.isEmpty() ? QStringLiteral("待上榜") : names.join(QStringLiteral("、")));
            podium[index].score->setText(names.isEmpty() ? QStringLiteral("—")
                : (names.size() == 1 ? QStringLiteral("%1 分") : QStringLiteral("并列 · %1 分")).arg(podiumPoints[index]));
        }
        add->setEnabled(loaded);
        headToHead->setEnabled(standings.size() > 1);
        if (!standings.isEmpty()) table->selectRow(selected);
        refreshEdit();
        if (showingExample) notice->setText(QStringLiteral("%1 位示例棋手  ·  %2 场示例对局").arg(profiles.size()).arg(matches.size()));
        else if (!loaded) notice->setText(loadError);
        else if (profiles.isEmpty()) notice->setText(QStringLiteral("先新建两位玩家，再到本地双人对弈选择身份。"));
        else if (matches.isEmpty()) notice->setText(QStringLiteral("双方使用档案完成一局本地双人对弈后即可上榜。"));
        else notice->setText(QStringLiteral("本地双人对局计分。胜 3 分、和 1 分、负 0 分，同分并列。"));
        {
            const QSignalBlocker blocked(player);
            player->clear();
            for (const auto &entry : profiles) player->addItem(entry.displayName(), entry.id);
            if (!standings.isEmpty()) player->setCurrentIndex(player->findData(standings[selected].profile.id));
        }
        refreshOpponents();
    };
    const auto reloadLocalRanking = [&](const QString &selection) {
        loadError.clear();
        localProfiles.clear();
        loaded = PlayerProfiles::load(localProfiles, &loadError);
        localMatches = PlayerProfiles::ratedMatches(localProfiles);
        showingExample = false;
        refreshRanking(selection);
    };
    QObject::connect(source, &QPushButton::clicked, &dialog, [&] {
        showingExample = !showingExample;
        refreshRanking(signedInPlayer.id);
    });
    const auto locatePlayer = [&] {
        if (showingExample) {
            showingExample = false;
            refreshRanking(signedInPlayer.id);
        }
        const auto entry = std::find_if(standings.cbegin(), standings.cend(),
            [&](const auto &standing) { return standing.profile.id == signedInPlayer.id; });
        if (entry == standings.cend()) {
            if (loaded) notice->setText(QStringLiteral("找不到当前账号的玩家档案。"));
            return;
        }
        const int row = int(entry - standings.cbegin());
        table->selectRow(row);
        table->scrollToItem(table->item(row, 0), QAbstractItemView::PositionAtCenter);
        table->setFocus();
        startRated->setVisible(entry->rank == 0);
        if (!entry->rank) notice->setText(localProfiles.size() < 2 ? QStringLiteral("添加一位对手，完成计分对局后上榜。")
            : QStringLiteral("你暂无计分战绩。完成一场计分对局后即可上榜。"));
    };
    QObject::connect(locate, &QPushButton::clicked, &dialog, locatePlayer);
    QObject::connect(startRated, &QPushButton::clicked, &dialog, [&] {
        if (configureRatedMatch(&dialog, record, signedInPlayer)) dialog.done(int(PlayerPageAction::StartRatedMatch));
        else {
            reloadLocalRanking(signedInPlayer.id);
            locatePlayer();
        }
    });
    QObject::connect(add, &QPushButton::clicked, &dialog, [&] {
        PlayerProfile profile;
        if (editProfile(&dialog, profile, signedInPlayer.id)) reloadLocalRanking(profile.id);
    });
    QObject::connect(edit, &QPushButton::clicked, &dialog, [&] {
        const int row = table->currentRow();
        if (showingExample || row < 0) return;
        auto profile = standings.at(row).profile;
        if (editProfile(&dialog, profile, signedInPlayer.id)) {
            if (profile.id == signedInPlayer.id) signedInPlayer = profile;
            reloadLocalRanking(profile.id);
        }
    });
    QObject::connect(table, &QTableWidget::itemSelectionChanged, &dialog, refreshEdit);
    QObject::connect(headToHead, &QPushButton::clicked, &dialog, [&] {
        const int row = table->currentRow();
        if (row < 0) return;
        player->setCurrentIndex(player->findData(standings.at(row).profile.id));
        tabs->setCurrentWidget(history);
    });
    QObject::connect(player, QOverload<int>::of(&QComboBox::currentIndexChanged), &dialog, refreshOpponents);
    QObject::connect(opponent, QOverload<int>::of(&QComboBox::currentIndexChanged), &dialog, refreshHistory);
    QObject::connect(games, &QListWidget::currentItemChanged, &dialog, [&](QListWidgetItem *item) {
        replay->setEnabled(item != nullptr);
    });
    const auto openMatch = [&] {
        if (!games->currentItem()) return;
        const int index = games->currentItem()->data(Qt::UserRole).toInt();
        QString error;
        if (showingExample) {
            const auto &sample = example.records.at(index);
            if (sample.validate(&error)) {
                record = sample;
                dialog.accept();
                return;
            }
        } else if (ChessRecord::load(matches.at(index).path, record, &error)) {
            dialog.accept();
            return;
        }
        summary->setText(error);
    };
    QObject::connect(replay, &QPushButton::clicked, &dialog, openMatch);
    QObject::connect(games, &QListWidget::itemDoubleClicked, &dialog, openMatch);
    refreshRanking(signedInPlayer.id);
    return static_cast<PlayerPageAction>(dialog.exec());
}
