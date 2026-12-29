#pragma once
#include "CallWorker.h"
#include "Design.h"
#include <QSpinBox>

namespace talk {
Profile initialProfile(const QString& directory);
void persist(const QString& directory, const Profile& profile);

class Settings final : public QFrame {
    Q_OBJECT
    bool fixedDemo;
    QComboBox *network, *mic, *speaker, *camera;
    QSpinBox *sip, *rtp;
    QLabel *explain, *problem;
    QPushButton *apply, *rescan;
    void loadAddresses(const QString& ip);
    void updateMode(bool defaults);
    void submit();
public:
    explicit Settings(bool demo);
    void load(Profile p, const Devices& devices);
    bool hasCamera(int id) const;
    void lock(bool locked);
    void report(QString error);
signals:
    void requested(talk::Profile p);
};
} // namespace talk
