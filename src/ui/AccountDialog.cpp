// SPDX-License-Identifier: GPL-3.0-or-later
#include "AccountDialog.h"
#include "game/PlayerProfiles.h"
#include <QDialog>
#include <QFormLayout>
#include <QFrame>
#include <QFutureWatcher>
#include <QIcon>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QVBoxLayout>
#include <QtConcurrentRun>

namespace {
class AccountDialog : public QDialog
{
public:
    using QDialog::QDialog;

    void reject() override
    {
        if (!busy) QDialog::reject();
    }

    bool busy = false;
};

struct AccountResult
{
    PlayerProfile profile;
    QString error;
};
}

bool chooseAccount(QWidget *parent, PlayerProfile &player)
{
    AccountDialog dialog(parent);
    dialog.setObjectName(QStringLiteral("accountDialog"));
    dialog.setWindowTitle(QStringLiteral("中国象棋 · 本机账号"));
    dialog.setWindowIcon(QIcon(QStringLiteral(":/images/chess.svg")));
    dialog.setMinimumWidth(380);

    auto *layout = new QVBoxLayout(&dialog);
    layout->setContentsMargins(24, 20, 24, 20);
    layout->setSpacing(12);
    auto *title = new QLabel(QStringLiteral("中国象棋"), &dialog);
    title->setObjectName(QStringLiteral("menuTitle"));
    title->setAlignment(Qt::AlignCenter);
    layout->addWidget(title);

    auto *card = new QFrame(&dialog);
    card->setObjectName(QStringLiteral("controlCard"));
    auto *form = new QFormLayout(card);
    form->setContentsMargins(16, 16, 16, 16);
    form->setVerticalSpacing(9);
    form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    auto *username = new QLineEdit(card);
    username->setObjectName(QStringLiteral("accountUsername"));
    username->setMaxLength(PlayerProfiles::usernameLimit);
    form->addRow(QStringLiteral("用户名"), username);
    auto *password = new QLineEdit(card);
    password->setObjectName(QStringLiteral("accountPassword"));
    password->setMaxLength(PlayerProfiles::passwordLimit);
    password->setEchoMode(QLineEdit::Password);
    form->addRow(QStringLiteral("密码"), password);
    auto *confirmation = new QLineEdit(card);
    confirmation->setObjectName(QStringLiteral("accountConfirmation"));
    confirmation->setMaxLength(PlayerProfiles::passwordLimit);
    confirmation->setEchoMode(QLineEdit::Password);
    form->addRow(QStringLiteral("确认密码"), confirmation);
    auto *nickname = new QLineEdit(card);
    nickname->setObjectName(QStringLiteral("accountNickname"));
    nickname->setMaxLength(PlayerProfiles::usernameLimit);
    nickname->setPlaceholderText(QStringLiteral("选填，默认使用用户名"));
    form->addRow(QStringLiteral("昵称"), nickname);
    auto *status = new QLabel(card);
    status->setObjectName(QStringLiteral("accountStatus"));
    status->setTextFormat(Qt::PlainText);
    status->setWordWrap(true);
    status->setMinimumHeight(status->fontMetrics().lineSpacing() * 2);
    form->addRow(status);
    layout->addWidget(card);

    auto *submit = new QPushButton(&dialog);
    submit->setObjectName(QStringLiteral("accountSubmit"));
    submit->setDefault(true);
    layout->addWidget(submit);
    auto *actions = new QHBoxLayout;
    auto *switchMode = new QPushButton(&dialog);
    switchMode->setObjectName(QStringLiteral("accountSwitchMode"));
    switchMode->setAutoDefault(false);
    auto *guest = new QPushButton(QStringLiteral("访客进入"), &dialog);
    guest->setObjectName(QStringLiteral("accountGuest"));
    guest->setAutoDefault(false);
    actions->addWidget(switchMode, 1);
    actions->addWidget(guest, 1);
    layout->addLayout(actions);
    for (auto *button : {submit, switchMode, guest}) button->setCursor(Qt::PointingHandCursor);

    bool registering = false;
    const auto showMode = [&] {
        for (auto *field : {confirmation, nickname}) {
            field->setVisible(registering);
            form->labelForField(field)->setVisible(registering);
        }
        password->clear();
        confirmation->clear();
        submit->setText(registering ? QStringLiteral("注册并登录") : QStringLiteral("登录"));
        switchMode->setText(registering ? QStringLiteral("返回登录") : QStringLiteral("注册账号"));
        status->setText(registering ? QStringLiteral("密码至少 8 个字符。")
                                    : QStringLiteral("使用本机账号登录，或选择访客进入。"));
        username->setFocus();
        dialog.adjustSize();
    };
    QObject::connect(switchMode, &QPushButton::clicked, &dialog, [&] {
        registering = !registering;
        showMode();
    });
    QObject::connect(guest, &QPushButton::clicked, &dialog, [&] {
        player = {};
        dialog.accept();
    });

    QFutureWatcher<AccountResult> verification;
    const auto setBusy = [&](bool busy) {
        dialog.busy = busy;
        for (auto *field : {username, password, confirmation, nickname}) field->setReadOnly(busy);
        for (auto *button : {submit, switchMode, guest}) button->setEnabled(!busy);
    };
    QObject::connect(&verification, &QFutureWatcher<AccountResult>::finished, &dialog, [&] {
        setBusy(false);
        const auto result = verification.result();
        if (result.profile.id.isEmpty()) {
            status->setText(result.error);
            auto *field = registering ? username : password;
            field->setFocus();
            field->selectAll();
        } else {
            player = result.profile;
            dialog.accept();
        }
    });
    QObject::connect(submit, &QPushButton::clicked, &dialog, [&] {
        if (dialog.busy) return;
        const QString user = username->text().trimmed();
        const QString secret = password->text();
        if (user.isEmpty()) {
            status->setText(QStringLiteral("请输入用户名。"));
            username->setFocus();
            return;
        }
        if (secret.isEmpty() || (registering && secret.size() < PlayerProfiles::passwordMinimum)) {
            status->setText(registering ? QStringLiteral("密码至少需要 8 个字符。") : QStringLiteral("请输入密码。"));
            password->setFocus();
            return;
        }
        if (registering && secret != confirmation->text()) {
            status->setText(QStringLiteral("两次输入的密码不一致。"));
            confirmation->setFocus();
            confirmation->selectAll();
            return;
        }
        setBusy(true);
        status->setText(registering ? QStringLiteral("正在创建账号…") : QStringLiteral("正在验证…"));
        verification.setFuture(QtConcurrent::run([registering, user, secret, name = nickname->text()] {
            AccountResult result;
            if (registering) PlayerProfiles::registerAccount(user, secret, name, result.profile, &result.error);
            else PlayerProfiles::authenticate(user, secret, result.profile, &result.error);
            return result;
        }));
    });
    showMode();
    return dialog.exec() == QDialog::Accepted;
}
