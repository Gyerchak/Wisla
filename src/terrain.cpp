#include "world.hpp"
#include <QPainter>
QJsonDocument readJson(QString file) {
    QFile f(file);
    if (!f.open(QIODevice::ReadOnly))
        throw std::runtime_error(("Cannot open " + file).toStdString());
    auto d = QJsonDocument::fromJson(f.readAll());
    if (d.isNull())
        throw std::runtime_error(("Invalid JSON in " + file).toStdString());
    return d;
}
void Raster::open(QString path, qint64 bytes) {
    file.setFileName("geography/" + path);
    if (!file.open(QIODevice::ReadOnly) || file.size() != bytes || !(ptr = file.map(0, bytes)))
        throw std::runtime_error(("Missing or incomplete terrain: " + file.fileName()).toStdString());
}
Terrain::Terrain() {
    height.open("dem.dat", 2LL * n * n);
    cover.open("cover.dat", n * n);
    int i = 0;
    for (int s : {4, 16, 32})
        overview[i++].open(QString("overview%1.grid").arg(s), 8LL * (n / s) * (n / s));
    auto path = [](QString name) {
        QPainterPath p;
        for (auto ring : readJson("geography/" + name + ".json").array())
            p.addPolygon(geometry(ring.toArray()));
        return p;
    };
    border = path("border");
    regions = path("regions");
    outline = path("outline");
}
bool Terrain::inside(P p) const {
    return border.contains(p);
}
bool Terrain::buildable(P p) const {
    return land(p).water < .5 && inside(p);
}
Land Terrain::land(P p, int step) const {
    const int size = n / step;
    int x = int((p.x() - west) / (32 * step)), y = int((north - p.y()) / (32 * step));
    if (x < 0 || y < 0 || x >= size || y >= size)
        return {.water = 1};
    int i = y * size + x;
    Land l;
    if (step == 1) {
        l.z = reinterpret_cast<const qint16 *>(height.ptr)[i];
        l.type = cover.ptr[i];
        l.tree = l.type == 10;
        l.crop = l.type == 40;
        l.water = l.type == 80 || (!l.type && l.z <= 0);
        l.built = l.type == 50;
        l.grass = l.type == 30;
        l.marsh = l.type == 90;
    } else {
        auto b = overview[step == 4 ? 0 : step == 16 ? 1 : 2].ptr + i * 8;
        l.z = qFromLittleEndian<qint16>(b);
        l.tree = b[2] / 255.;
        l.crop = b[3] / 255.;
        l.built = b[4] / 255.;
        l.water = b[5] / 255.;
        l.grass = b[6] / 255.;
        l.marsh = b[7] / 255.;
        if (l.z <= 0 && l.water + l.tree + l.crop + l.grass + l.built + l.marsh < .05)
            l.water = 1;
    }
    return l;
}
// Orthographic relief sampled from the closest grid. All layers share metric coordinates.
QImage Terrain::render(QSize size, P origin, double mpp, double tilt, int layer, bool settled) const {
    QImage out(size, QImage::Format_RGB32);
    // At street scale shade once per measured sample, interpolate colours in
    // display space and add metre-anchored surface variation. Picking stays exact.
    if (mpp < 12) {
        P first(west + 32 * std::floor((origin.x() - west) / 32) - 16,
                north - 32 * std::floor((north - origin.y()) / 32) + 16);
        int cols = std::ceil(size.width() * mpp / 32) + 4,
            rows = std::ceil(size.height() * mpp / (tilt * 32)) + 4;
        auto samples = render({cols, rows}, first, 32, 1, layer, settled);
        QPainter up(&out);
        up.setRenderHint(QPainter::SmoothPixmapTransform);
        up.drawImage(QRectF((first.x() - origin.x() - 16) / mpp, (origin.y() - first.y() - 16) * tilt / mpp,
                            cols * 32 / mpp, rows * 32 * tilt / mpp),
                     samples);
        up.end();
        auto pixels = reinterpret_cast<QRgb *>(out.bits());
#pragma omp parallel for num_threads(4)
        for (int y = 0; y < size.height(); ++y) {
            const auto v = unsigned(std::llround((origin.y() - y * mpp / tilt) * 3));
            for (int x = 0; x < size.width(); ++x) {
                unsigned hash =
                    unsigned(std::llround((origin.x() + x * mpp) * 3)) * 1664525u ^ v * 2654435761u;
                hash ^= hash >> 13;
                hash *= 0x85ebca6b;
                int noise = int(hash >> 28) - 7;
                auto &rgb = pixels[y * size.width() + x];
                rgb = qRgb(clamp(qRed(rgb) + noise, 0, 255), clamp(qGreen(rgb) + noise, 0, 255),
                           clamp(qBlue(rgb) + noise, 0, 255));
            }
        }
        return out;
    }
    int step = mpp >= 950 ? 32 : mpp >= 275 ? 16 : mpp >= 56 ? 4 : 1;
    double pitch = 32. * step;
    auto dest = reinterpret_cast<QRgb *>(out.bits());
    const int w = size.width(), h = size.height();
#pragma omp parallel for num_threads(5)
    for (int y = 0; y < h; y++) {
        for (int x = 0; x < w; x++) {
            P p = origin + P(x * mpp, -y * mpp / tilt);
            Land a = land(p, step);
            int z = a.z;
            double dx = land(p + P(pitch, 0), step).z - land(p - P(pitch, 0), step).z;
            double dy = land(p - P(0, pitch), step).z - land(p + P(0, pitch), step).z;
            double light = std::tanh((dx + dy) / (pitch * (step == 1 ? .8 : .18))) * .32;
            unsigned u = (unsigned)(p.x() + 1e6) * 1597334677u ^ (unsigned)(p.y() + 1e6) * 3812015801u;
            u ^= u >> 13;
            u *= 0x85ebca6b;
            u ^= u >> 16;
            double grain = ((u & 255) / 255. - .5) * (mpp <= 16 ? .059 : .034);
            double f = a.tree, c = a.crop, b = settled ? a.built : 0;
            double high = clamp((z - 260) / 1450., 0., 1.);
            double r = 154 + 37 * c - 83 * f + 25 * b - 36 * a.marsh + high * 42;
            double g = 174 + 7 * c - 55 * f - 11 * b - 24 * a.marsh + high * 11;
            double blue = 124 - 6 * c - 26 * f + 26 * b - 4 * a.marsh + high * 28;
            double water = a.water;
            if (layer == 1) {
                double k = clamp(z / 500., 0., 1.);
                r = 77 + 127 * k + high * 46;
                g = 139 + 42 * k + high * 50;
                blue = 122 - 15 * k + high * 111;
                if (z > 0 && z % (step >= 16 ? 100 : 25) < (step >= 16 ? 4 : 1))
                    light -= .11;
            } else if (layer == 2) {
                r = 121 + 103 * c - 92 * f;
                g = 141 + 44 * c - 31 * f;
                blue = 122 - 52 * c - 37 * f;
            } else if (layer == 3) {
                r = 94 + 58 * b;
                g = 133 + 21 * b;
                blue = 117 + 40 * b;
                water = std::sqrt(water);
            }
            if (mpp <= 32 && layer == 0) {
                // Muted ground under street geometry.
                r += b * 12;
                g += b * 13;
                blue += b * 12;
            }
            auto channel = [&](double v, double ocean) {
                return clamp(int(v * (1 + light + grain) * (1 - water) + (ocean + grain * 80) * water), 0,
                             255);
            };
            // The elevation cache ends outside the national border. Fade that outer
            // margin into the atlas background, never represent the cut as a coastline.
            double margin =
                std::min({p.x() - west, west + 819200 - p.x(), north - p.y(), p.y() - north + 819200});
            double fade = clamp(margin / 54000., 0., 1.);
            fade = fade * fade * (3. - 2. * fade);
            auto mix = [&](double v, double sea) { return int(channel(v, sea) * fade + sea * (1 - fade)); };
            dest[y * w + x] = qRgb(mix(r, 48), mix(g, 111), mix(blue, 140));
        }
    }
    return out;
}
