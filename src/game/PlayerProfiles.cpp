// SPDX-License-Identifier: GPL-3.0-or-later
#include "PlayerProfiles.h"
#include "GameSession.h"
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLockFile>
#include <QPasswordDigestor>
#include <QRandomGenerator>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSet>
#include <QStandardPaths>
#include <QUuid>
#include <algorithm>

namespace {
constexpr int profileLimit = 100;
constexpr int nicknameLimit = 24;
constexpr int saltSize = 16;
constexpr int digestSize = 32;
constexpr int passwordIterations = 600000;

struct StoredPlayer
{
    PlayerProfile profile;
    QString username;
    QByteArray salt;
    QByteArray passwordDigest;
};

QString profilePath()
{
    return QDir(QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation))
        .filePath(QStringLiteral("players.json"));
}

bool fail(QString *error, const QString &message)
{
    if (error) *error = message;
    return false;
}

QString nameKey(const QString &name)
{
    return name.normalized(QString::NormalizationForm_KC).toCaseFolded();
}

bool validNickname(const QString &name)
{
    return !name.isEmpty() && name.size() <= nicknameLimit && name == name.trimmed()
        && name != QStringLiteral("访客") && !name.contains('<') && !name.contains('>')
        && std::all_of(name.begin(), name.end(), [](QChar ch) { return ch.isPrint(); });
}

bool validUsername(const QString &username)
{
    static const QRegularExpression allowed(QStringLiteral("\\A[\\p{L}\\p{N}][\\p{L}\\p{N}_.-]*\\z"));
    return username.size() <= PlayerProfiles::usernameLimit && username != QStringLiteral("访客")
        && allowed.match(username).hasMatch();
}

QByteArray passwordDigest(const QString &password, const QByteArray &salt)
{
    return QPasswordDigestor::deriveKeyPbkdf2(QCryptographicHash::Sha256, password.toUtf8(),
                                             salt, passwordIterations, digestSize);
}

bool loadPlayers(QVector<StoredPlayer> &players, QString *error)
{
    QFile file(profilePath());
    if (!file.exists()) {
        players.clear();
        return true;
    }
    if (!file.open(QIODevice::ReadOnly)) return fail(error, file.errorString());
    const QByteArray data = file.read(128 * 1024 + 1);
    const auto document = QJsonDocument::fromJson(data);
    const auto object = document.object();
    const auto rows = object.value(QStringLiteral("profiles"));
    const int version = object.value(QStringLiteral("version")).toInt();
    if (data.size() > 128 * 1024 || (version != 1 && version != 2) ||
        !rows.isArray() || rows.toArray().size() > profileLimit)
        return fail(error, QStringLiteral("玩家档案文件格式无效"));

    QVector<StoredPlayer> loaded;
    QSet<QString> ids;
    QSet<QString> names;
    QSet<QString> usernames;
    const auto choices = PlayerProfiles::avatars();
    for (const auto &value : rows.toArray()) {
        const auto row = value.toObject();
        PlayerProfile profile{row.value(QStringLiteral("id")).toString(), row.value(QStringLiteral("name")).toString(),
                              row.value(QStringLiteral("avatar")).toString()};
        const QUuid uuid(profile.id);
        const QString key = nameKey(profile.name);
        if (uuid.isNull() || uuid.toString(QUuid::WithoutBraces) != profile.id
            || !validNickname(profile.name) || !choices.contains(profile.avatar)
            || ids.contains(profile.id) || names.contains(key))
            return fail(error, QStringLiteral("玩家档案内容无效"));
        StoredPlayer player{profile, {}, {}, {}};
        if (row.contains(QStringLiteral("account"))) {
            const auto account = row.value(QStringLiteral("account")).toObject();
            player.username = account.value(QStringLiteral("username")).toString();
            const auto saltHex = account.value(QStringLiteral("salt")).toString().toLatin1();
            const auto digestHex = account.value(QStringLiteral("digest")).toString().toLatin1();
            player.salt = QByteArray::fromHex(saltHex);
            player.passwordDigest = QByteArray::fromHex(digestHex);
            const QString usernameKey = nameKey(player.username);
            if (version != 2 || !validUsername(player.username) || usernames.contains(usernameKey)
                || player.salt.size() != saltSize || player.salt.toHex() != saltHex
                || player.passwordDigest.size() != digestSize || player.passwordDigest.toHex() != digestHex)
                return fail(error, QStringLiteral("账号数据格式无效"));
            player.profile.registered = true;
            usernames.insert(usernameKey);
        }
        ids.insert(profile.id);
        names.insert(key);
        loaded.append(player);
    }
    players = std::move(loaded);
    return true;
}

bool savePlayer(StoredPlayer &player, const QString &signedInId, QString *error)
{
    auto &candidate = player.profile;
    candidate.name = candidate.name.trimmed();
    if (!validNickname(candidate.name))
        return fail(error, QStringLiteral("请输入 1–24 个可显示字符，昵称不能是“访客”或含尖括号。"));
    if (!PlayerProfiles::avatars().contains(candidate.avatar))
        return fail(error, QStringLiteral("请选择一个棋子头像。"));

    const QString path = profilePath();
    if (!QDir().mkpath(QFileInfo(path).absolutePath()))
        return fail(error, QStringLiteral("无法创建玩家档案目录"));
    QLockFile lock(path + QStringLiteral(".lock"));
    if (!lock.tryLock(100))
        return fail(error, QStringLiteral("另一实例正在保存玩家档案，请重试。"));
    QVector<StoredPlayer> players;
    if (!loadPlayers(players, error)) return false;

    const QString key = nameKey(candidate.name);
    const QString usernameKey = nameKey(player.username);
    if (!usernameKey.isEmpty() && std::any_of(players.cbegin(), players.cend(), [&](const StoredPlayer &other) {
            return nameKey(other.username) == usernameKey;
        }))
        return fail(error, QStringLiteral("这个用户名已被注册。"));
    const auto duplicate = std::find_if(players.cbegin(), players.cend(), [&](const StoredPlayer &other) {
        return other.profile.id != candidate.id && nameKey(other.profile.name) == key;
    });
    if (duplicate != players.cend()) return fail(error, QStringLiteral("这个昵称已被使用，请另选昵称。"));
    if (candidate.id.isEmpty()) {
        if (players.size() >= profileLimit) return fail(error, QStringLiteral("最多可保存 100 个玩家档案。"));
        candidate.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
        players.append(player);
    } else {
        const auto existing = std::find_if(players.begin(), players.end(), [&](const StoredPlayer &other) {
            return other.profile.id == candidate.id;
        });
        if (existing == players.end()) return fail(error, QStringLiteral("未找到要编辑的玩家档案。"));
        if (existing->profile.registered && signedInId != candidate.id)
            return fail(error, QStringLiteral("请登录对应账号后再编辑档案。"));
        candidate.registered = existing->profile.registered;
        existing->profile = candidate;
    }

    QJsonArray rows;
    int version = 1;
    for (const auto &entry : players) {
        const auto &profile = entry.profile;
        QJsonObject row{{"id", profile.id}, {"name", profile.name}, {"avatar", profile.avatar}};
        if (profile.registered) {
            version = 2;
            row.insert(QStringLiteral("account"), QJsonObject{{"username", entry.username},
                {"salt", QString::fromLatin1(entry.salt.toHex())},
                {"digest", QString::fromLatin1(entry.passwordDigest.toHex())}});
        }
        rows.append(row);
    }
    const auto data = QJsonDocument(QJsonObject{{"version", version}, {"profiles", rows}}).toJson(QJsonDocument::Compact);
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly) || file.write(data) != data.size() || !file.commit())
        return fail(error, file.errorString());
    return true;
}
}

QString PlayerProfile::displayName() const
{
    return QStringLiteral("%1 · %2").arg(avatar, name);
}

QStringList PlayerProfiles::avatars()
{
    return {QStringLiteral("帅"), QStringLiteral("将"), QStringLiteral("车"),
            QStringLiteral("马"), QStringLiteral("炮"), QStringLiteral("相")};
}

bool PlayerProfiles::load(QVector<PlayerProfile> &profiles, QString *error)
{
    QVector<StoredPlayer> players;
    if (!loadPlayers(players, error)) return false;
    profiles.clear();
    profiles.reserve(players.size());
    for (const auto &player : players) profiles.append(player.profile);
    return true;
}

bool PlayerProfiles::save(PlayerProfile &profile, QString *error, const QString &signedInId)
{
    StoredPlayer player{{profile.id, profile.name, profile.avatar}, {}, {}, {}};
    if (!savePlayer(player, signedInId, error)) return false;
    profile = player.profile;
    return true;
}

bool PlayerProfiles::registerAccount(const QString &username, const QString &password, const QString &nickname,
                                    PlayerProfile &profile, QString *error)
{
    const QString cleanUsername = username.trimmed();
    if (!validUsername(cleanUsername))
        return fail(error, QStringLiteral("用户名须以字母或数字开头，最多 24 个字符，可含汉字、字母、数字及 _ . -。"));
    if (password.size() < passwordMinimum || password.size() > passwordLimit || password.trimmed().isEmpty())
        return fail(error, QStringLiteral("请输入 8–128 个字符的密码，且不能全为空白。"));

    const QString displayName = nickname.trimmed().isEmpty() ? cleanUsername : nickname.trimmed();
    StoredPlayer player{{{}, displayName, avatars().first(), true}, cleanUsername, {}, {}};
    quint32 salt[saltSize / sizeof(quint32)];
    QRandomGenerator::system()->fillRange(salt);
    player.salt = QByteArray(reinterpret_cast<const char *>(salt), saltSize);
    player.passwordDigest = passwordDigest(password, player.salt);
    if (player.passwordDigest.size() != digestSize)
        return fail(error, QStringLiteral("无法处理密码，请重试。"));
    if (!savePlayer(player, {}, error)) return false;
    profile = player.profile;
    return true;
}

bool PlayerProfiles::authenticate(const QString &username, const QString &password, PlayerProfile &profile, QString *error)
{
    profile = {};
    const QString key = nameKey(username.trimmed());
    const QString invalid = QStringLiteral("用户名或密码错误。");
    if (key.isEmpty() || password.isEmpty() || password.size() > passwordLimit) return fail(error, invalid);
    QVector<StoredPlayer> players;
    if (!loadPlayers(players, error)) return false;
    const auto player = std::find_if(players.cbegin(), players.cend(), [&](const StoredPlayer &entry) {
        return nameKey(entry.username) == key;
    });
    if (player == players.cend()) return fail(error, invalid);
    const auto digest = passwordDigest(password, player->salt);
    if (digest.size() != digestSize) return fail(error, invalid);
    unsigned char difference = 0;
    for (int index = 0; index < digestSize; ++index)
        difference |= static_cast<unsigned char>(digest.at(index) ^ player->passwordDigest.at(index));
    if (difference != 0) return fail(error, invalid);
    profile = player->profile;
    return true;
}

QVector<PlayerMatch> PlayerProfiles::ratedMatches(const QVector<PlayerProfile> &profiles)
{
    QVector<PlayerMatch> matches;
    if (profiles.size() < 2) return matches;
    QSet<QString> ids;
    for (const auto &profile : profiles) ids.insert(profile.id);
    for (const auto &path : GameSession::files(true)) {
        ChessRecord record;
        if (ChessRecord::load(path, record) && record.outcome != 0 && !record.computer && !record.moves.isEmpty()
            && ids.contains(record.redPlayerId) && ids.contains(record.blackPlayerId))
            matches.append({path, QFileInfo(path).lastModified(), record.redPlayerId, record.blackPlayerId, record.outcome});
    }
    return matches;
}

QVector<PlayerStanding> PlayerProfiles::standings(const QVector<PlayerProfile> &profiles, const QVector<PlayerMatch> &matches)
{
    QVector<PlayerStanding> results;
    QHash<QString, int> indexes;
    for (const auto &profile : profiles) {
        indexes.insert(profile.id, results.size());
        results.append({profile});
    }
    for (const auto &match : matches) {
        const int redIndex = indexes.value(match.redId, -1);
        const int blackIndex = indexes.value(match.blackId, -1);
        if (redIndex < 0 || blackIndex < 0 || redIndex == blackIndex) continue;
        auto &red = results[redIndex];
        auto &black = results[blackIndex];
        if (match.outcome == 1) {
            ++red.wins;
            ++black.losses;
        } else if (match.outcome == 2) {
            ++black.wins;
            ++red.losses;
        } else if (match.outcome == 3) {
            ++red.draws;
            ++black.draws;
        }
    }
    std::sort(results.begin(), results.end(), [](const PlayerStanding &a, const PlayerStanding &b) {
        if ((a.games() == 0) != (b.games() == 0)) return a.games() != 0;
        if (a.points() != b.points()) return a.points() > b.points();
        return a.profile.name < b.profile.name;
    });
    int rank = 0;
    int lastPoints = -1;
    for (int index = 0; index < results.size() && results[index].games(); ++index) {
        auto &entry = results[index];
        const int points = entry.points();
        if (points != lastPoints) {
            rank = index + 1;
            lastPoints = points;
        }
        entry.rank = rank;
    }
    return results;
}
