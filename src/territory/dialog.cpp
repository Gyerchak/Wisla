#include "bootstrap.hpp"
#include "game.hpp"
#include "sheet.hpp"
#include <QComboBox>
#include <QFileDialog>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QProgressDialog>
#include <QStorageInfo>
#include <QThread>
#include <atomic>
#include <memory>

namespace {
QString storage(qint64 bytes) {
    if (bytes >= 1000000000)
        return QString::number(bytes / 1e9, 'f', 2) + " GB";
    return QString::number(bytes / 1e6, 'f', 1) + " MB";
}
QString number(qint64 count) {
    return QLocale(QLocale::English).toString(count);
}
struct Task {
    territory::Region region;
    QString input;
};
QString installOne(QWidget *parent, const Task &job, QString prefix) {
    QProgressDialog bar("Preparing " + job.region.name, "Stop", 0, 1000, parent);
    bar.setWindowTitle("Wisła  /  " + prefix + job.region.name);
    bar.setMinimumWidth(std::min(450, parent->width() - 30));
    bar.setAutoReset(false);
    bar.setAutoClose(false);
    bar.setMinimumDuration(0);
    bar.setWindowModality(Qt::ApplicationModal);
    QEventLoop wait;
    std::atomic_bool cancelled = false;
    QString error;
    const auto root = QDir::currentPath();
    auto worker = std::unique_ptr<QThread>(QThread::create([&] {
        try {
            int last = -1;
            QString stage;
            territory::install(job.region, root, job.input, [&](QString label, int step) {
                if (cancelled.load())
                    throw std::runtime_error("Stopped. Completed maps are still available.");
                if (step == last && label == stage)
                    return;
                last = step;
                stage = label;
                QMetaObject::invokeMethod(
                    &bar,
                    [&, label, step] {
                        if (cancelled.load())
                            return;
                        bar.setLabelText(prefix + job.region.name + "\n" + label + "   ·   " +
                                         QString::number(step / 10) + "%");
                        bar.setValue(step);
                    },
                    Qt::QueuedConnection);
            });
        } catch (const std::exception &e) {
            error = QString::fromUtf8(e.what());
        }
    }));
    QObject::connect(&bar, &QProgressDialog::canceled, &wait, [&] { cancelled.store(true); });
    QObject::connect(worker.get(), &QThread::finished, &wait, &QEventLoop::quit);
    bar.show();
    worker->start();
    wait.exec();
    cancelled.store(true);
    worker->wait();
    return error;
}
} // namespace
void Game::offlineAtlas() {
    if (room.active()) {
        inform("Install local maps between multiplayer sessions.");
        return;
    }
    const QScopedValueRollback<int> pause(speed, 0);
    Sheet d(this, "Offline atlas");
    const auto &catalog = territory::catalogue();
    auto summary = d.label("", "metric");
    auto row = d.row();
    auto search = new QLineEdit;
    search->setPlaceholderText("Find a country or an island");
    search->setClearButtonEnabled(true);
    auto filter = new QComboBox;
    filter->addItems({"All regions", "To install", "On this device"});
    row->addWidget(search, 1);
    row->addWidget(filter);
    auto list = new QListWidget;
    list->setMinimumHeight(155);
    list->setUniformItemSizes(true);
    list->setSelectionMode(QAbstractItemView::ExtendedSelection);
    list->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    list->setTextElideMode(Qt::ElideMiddle);
    d.body->addWidget(list, 1);
    auto details = d.label("", "metric");
    auto text =
        d.label("Prepared maps come from the Wisła release. Other regions are built on this device from "
                "Geofabrik extracts. Downloads can resume. Zoom in on a populated map to see local detail.");
    auto tools = d.row();
    auto poland = d.button(tools, "Polish provinces");
    auto files = d.button(tools, "Open files…");
    tools->addStretch();
    auto one = d.button(tools, "Install selected", "primary");
    auto foot = d.row();
    auto all = d.button(foot, "Install whole atlas");
    foot->addStretch();
    auto close = d.button(foot, "Done");
    d.label("Map data © OpenStreetMap contributors · ODbL 1.0   /   Extracts by Geofabrik");
    const auto &focus = w.towns[selected];
    auto point = mpp < 20 ? centre : site >= 0 && w.continental ? w.atlas->places[site].pos : focus.pos;
    const auto cc = w.continental ? w.countryCode(point) : focus.nation;
    QString current = territory::sourceFor(
        cc, geo::degrees(point), site >= 0 && w.continental ? w.atlas->places[site].code : focus.code);
    auto selectedMaps = [&] {
        std::vector<Task> tasks;
        for (auto item : list->selectedItems()) {
            const auto key = item->data(Qt::UserRole).toString();
            if (!offline.ready(key))
                tasks.push_back({territory::region(key), {}});
        }
        return tasks;
    };
    auto selection = [&] {
        const auto tasks = selectedMaps();
        one->setEnabled(!tasks.empty());
        auto picked = list->selectedItems();
        if (picked.size() != 1) {
            qint64 transfer = 0;
            for (const auto &item : tasks)
                transfer += item.region.downloadSize();
            details->setText(picked.empty() ? "Choose a region to see the source and download size."
                                            : QString("%1 selected    ·    %2 remaining   /   %3")
                                                  .arg(picked.size())
                                                  .arg(tasks.size())
                                                  .arg(storage(transfer)));
            return;
        }
        const auto &r = territory::region(picked.front()->data(Qt::UserRole).toString());
        const auto local = offline.status(r.id);
        QString detail;
        if (local.ready())
            detail = number(local.buildings) + " buildings   ·   " + number(local.lines) +
                     " road and rail sections";
        else if (!local.failure.isEmpty())
            detail = "Repair map   ·   " + local.failure;
        else if (r.packed)
            detail = "Prepared map   ·   " + storage(r.packed) + " download";
        else
            detail = "Build locally   ·   " + storage(r.bytes) + " download   ·   Allow about " +
                     storage(6 * r.bytes) + " free";
        details->setText(r.name + "   /   " + number(r.places) + " locations\n" + detail);
    };
    const auto provinces = bootstrap::provinces();
    auto display = [&] {
        const QSignalBlocker lock(list);
        list->clear();
        int installed = 0, polish = 0;
        qint64 used = 0, transfer = 0;
        QListWidgetItem *match = nullptr;
        QString query = geo::searchable(search->text()).trimmed();
        for (const auto &r : catalog) {
            auto local = offline.status(r.id);
            const bool has = local.ready();
            if (has) {
                ++installed;
                used += local.bytes;
            } else
                transfer += r.downloadSize();
            if ((filter->currentIndex() == 1 && has) || (filter->currentIndex() == 2 && !has))
                continue;
            if (!query.isEmpty() &&
                !geo::searchable(r.name + " " + r.label + " " + r.countries.join(" ")).contains(query))
                continue;
            auto size = storage(has ? local.bytes : r.downloadSize());
            auto state = has                        ? "Ready"
                         : !local.failure.isEmpty() ? "Repair"
                         : r.packed                 ? "Map pack"
                                                    : "Local build";
            auto row = new QListWidgetItem(r.name + "    ·    " + size + "    /    " + state, list);
            row->setData(Qt::UserRole, r.id);
            row->setToolTip(r.name + "\n" + r.label + " · " + r.countries.join(", ") + "\n" + r.dated);
            if (r.id == current)
                match = row;
        }
        for (auto entry : provinces) {
            auto o = entry.toObject();
            if (bootstrap::installed(o))
                ++polish;
            else
                transfer += o["bytes"].toInteger();
        }
        if (match)
            list->setCurrentItem(match);
        else if (list->count())
            list->setCurrentRow(0);
        if (list->currentItem())
            list->scrollToItem(list->currentItem(), QAbstractItemView::PositionAtCenter);
        summary->setText(QString("%1 / %2 regions ready    ·    %3 regional data\nPoland   %4 / 16 provinces "
                                 "   ·    %5 to download for the whole atlas")
                             .arg(installed)
                             .arg(catalog.size())
                             .arg(storage(used))
                             .arg(polish)
                             .arg(storage(transfer)));
        all->setEnabled(transfer > 0);
        selection();
    };
    auto run = [&](std::vector<Task> jobs, bool complete, bool userFiles) {
        qint64 transfer = 0, peak = 0;
        QJsonArray extras;
        if (complete) {
            for (auto entry : provinces)
                if (!bootstrap::installed(entry.toObject())) {
                    transfer += entry.toObject()["bytes"].toInteger();
                    extras.append(entry);
                }
        }
        for (auto &job : jobs) {
            current = job.region.id;
            if (!userFiles)
                transfer += job.region.downloadSize();
            peak = std::max(peak, job.region.packed ? job.region.packed * 2 : job.region.bytes * 6);
        }
        auto space = QStorageInfo(QDir::currentPath()).bytesAvailable();
        if (!userFiles) {
            if (jobs.empty() && extras.empty())
                return;
            auto body =
                QString("Download approximately %1 for %2 regions and %3 Polish provinces?\n\n%4 free on "
                        "this device. Large extracts need temporary working space while the game indexes "
                        "them. The largest operation may use about %5.\n\nGitHub and Geofabrik receive "
                        "requests for the regions you choose. OpenStreetMap coverage varies. An expired "
                        "extract is replaced by its current edition.")
                    .arg(storage(transfer))
                    .arg(jobs.size())
                    .arg(extras.size())
                    .arg(storage(space), storage(std::max<qint64>(peak, extras.empty() ? 0 : 1200000000)));
            if (QMessageBox::question(&d, "Install offline detail", body,
                                      QMessageBox::Yes | QMessageBox::Cancel,
                                      QMessageBox::Cancel) != QMessageBox::Yes)
                return;
        }
        QString message;
        int completed = 0;
        try {
            for (auto province : extras)
                if (!bootstrap::obtain(province.toObject()))
                    throw std::runtime_error("Polish map installation stopped.");
            for (auto &job : jobs) {
                current = job.region.id;
                message = installOne(&d, job, QString("%1 / %2   ·   ").arg(completed + 1).arg(jobs.size()));
                if (!message.isEmpty()) {
                    message = job.region.name + "    ·    " + message;
                    break;
                }
                ++completed;
            }
        } catch (const std::exception &e) {
            message = QString::fromUtf8(e.what());
        }
        offline.refresh();
        readExtras();
        invalidate();
        display();
        if (message.isEmpty())
            text->setText(
                QString("Installed %1 regional maps and %2 provinces. The new data is available offline.")
                    .arg(completed)
                    .arg(extras.size()));
        else {
            text->setText(message);
            QMessageBox::information(&d, "Map installation", message);
        }
    };
    connect(search, &QLineEdit::textChanged, &d, display);
    connect(filter, &QComboBox::currentIndexChanged, &d, display);
    connect(list, &QListWidget::itemSelectionChanged, &d, selection);
    connect(one, &QPushButton::clicked, &d, [&] { run(selectedMaps(), false, false); });
    connect(all, &QPushButton::clicked, &d, [&] {
        std::vector<Task> jobs;
        for (auto &r : catalog)
            if (!offline.ready(r.id))
                jobs.push_back({r, {}});
        std::stable_sort(jobs.begin(), jobs.end(),
                         [](auto &a, auto &b) { return a.region.downloadSize() < b.region.downloadSize(); });
        run(std::move(jobs), true, false);
    });
    connect(files, &QPushButton::clicked, &d, [&] {
        auto paths = QFileDialog::getOpenFileNames(&d, "Choose a Wisła pack or a matching Geofabrik extract",
                                                   {}, "Atlas maps (*.wcity *.osm.pbf *.pbf);;All files (*)");
        if (paths.isEmpty())
            return;
        std::vector<Task> jobs;
        QSet<QString> selectedKeys;
        for (auto path : paths) {
            auto info = QFileInfo(path);
            auto it = std::find_if(catalog.begin(), catalog.end(), [&](const auto &r) {
                if (path.startsWith("content://") && paths.size() == 1 && list->currentItem())
                    return list->currentItem()->data(Qt::UserRole).toString() == r.id;
                return (r.packed && info.size() == r.packed) || info.size() == r.bytes;
            });
            if (it == catalog.end()) {
                QMessageBox::warning(&d, "Unrecognised map",
                                     info.fileName() + " does not match this atlas edition.");
                return;
            }
            if (!offline.ready(it->id) && !selectedKeys.contains(it->id)) {
                jobs.push_back({*it, path});
                selectedKeys.insert(it->id);
            }
        }
        if (jobs.empty()) {
            text->setText("Those regions are already installed.");
            return;
        }
        run(std::move(jobs), false, true);
    });
    connect(poland, &QPushButton::clicked, &d, [&] {
        fetchProvince(true);
        display();
    });
    connect(close, &QPushButton::clicked, &d, &QDialog::accept);
    display();
    d.exec();
}
