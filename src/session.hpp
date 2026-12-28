#pragma once
#include "city/simulation.hpp"
#include <QTcpServer>
#include <QTcpSocket>
#include <functional>

// One shared transport authority per room. A guest never runs the shared graph.
class Session : public QObject {
  public:
    explicit Session(World &world);
    ~Session() override;
    static constexpr int defaultPort = 32731;
    static constexpr int maxPlayers = 8;
    enum Mode { Offline, Hosting, Joining, Guest };
    struct Player {
        QString name, code;
        int town = -1;
    };
    Mode mode = Offline;
    World &w;
    Player me;
    CitySimulation city;
    QMap<QString, Player> players;
    int speed = 0;
    QString invite, lastError;
    QString saveFile = "saves/multiplayer.json";
    std::function<void()> joined, ended, refresh;
    std::function<void(QString)> message;
    bool active() const { return mode == Hosting || mode == Guest; }
    bool host() const { return mode == Hosting; }
    bool guest() const { return mode == Guest; }
    quint16 port() const { return listener.serverPort(); }
    bool open(QString name, QString code, quint16 port, bool populated, bool resume = false,
              QHostAddress address = QHostAddress::AnyIPv4);
    void join(QString address, quint16 port, QString key, QString name, QString code);
    void stop();
    bool save() const;
    void setSpeed(int rate);
    void advance();
    void changed();
    bool controls(int budget) const;
    bool canEdit(int project) const;
    QString submit(QJsonObject command);
    static QJsonObject construction(const Project &p, bool row = false);
    static QJsonObject edit(int index, QString type, P pos = {}, int value = 0);
    // Persisted checkpoints belong to cities, not to sockets.
    QMap<QString, CitySimulation> checkpoints;
    qint64 revision = 0;

  private:
    struct Peer {
        QByteArray input;
        Player player;
        qint64 seen = 0, window = 0;
        int frames = 0;
    };
    QTcpServer listener;
    QTcpSocket *upstream = nullptr;
    QMap<QTcpSocket *, Peer> peers;
    QTimer flush, heartbeat;
    QElapsedTimer clock;
    bool stopping = false;
    void watch(QTcpSocket *);
    void read(QTcpSocket *);
    void disconnected(QTcpSocket *);
    void received(QTcpSocket *, const QJsonObject &);
    void report(QString);
    void send(QTcpSocket *, const QJsonObject &);
    void reject(QTcpSocket *, QString);
    void broadcast();
    bool claim(Player &, QString name, QString code);
    QString apply(const QJsonObject &data, const Player &actor, bool master);
    bool acceptSnapshot(const QJsonObject &);
    void checkpoint();
    void applyCityResults();
};
