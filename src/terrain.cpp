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
    file.setFileName(path.startsWith("landscape/") ? path : "geography/" + path);
    if (!file.open(QIODevice::ReadOnly) || file.size() != bytes || !(ptr = file.map(0, bytes)))
        throw std::runtime_error(("Missing or incomplete terrain: " + file.fileName()).toStdString());
}
Terrain::Terrain() {
    height.open("dem.dat", 2LL * n * n);
    globalDEM.open("landscape/relief.grid", 2LL * geo::width * geo::height);
    globalCover.open("landscape/land.grid", 1LL * geo::width * geo::height);
    for (auto window : readJson("landscape/centres.json").array()) {
        auto a = window.toArray();
        QRectF r(a[1].toDouble(), a[2].toDouble() - a[4].toDouble(), a[3].toDouble(), a[4].toDouble());
        for (int x = int(std::floor(r.left() * 8)); x <= int(std::floor(r.right() * 8)); ++x)
            for (int y = int(std::floor(r.top() * 8)); y <= int(std::floor(r.bottom() * 8)); ++y)
                reliefCells[x * 1000 + y].push_back(int(reliefWindows.size()));
        reliefWindows.push_back(r);
    }
    cityDEM.open("landscape/centres.grid", qint64(reliefWindows.size()) * 256 * 256 * 2);
    static const QByteArray coverWindows = [] {
        QFile f(":/landscape/citycover/centres.qz");
        if (!f.open(QIODevice::ReadOnly))
            throw std::runtime_error("Missing city land cover");
        auto data = f.readAll();
        if (data.size() < 4 || qFromBigEndian<quint32>(data.constData()) != 4719 * 96 * 96)
            throw std::runtime_error("Incorrect city land-cover dimensions");
        return qUncompress(data);
    }();
    if (coverWindows.size() != qsizetype(reliefWindows.size()) * 96 * 96)
        throw std::runtime_error("City land cover does not match the terrain edition");
    cityCover = coverWindows;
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
namespace {
P fastGeo(P point) {
    if (std::abs(point.x() - geo::cx) > 15.4 * geo::mx || std::abs(point.y() - geo::cy) > 11.8 * geo::my)
        return {19 + (point.x() - geo::cx) / geo::mx, 52 + (point.y() - geo::cy) / geo::my};
    // A small inverse-projection mesh keeps the per-pixel camera path cheap.
    static const auto nodes = [] {
        vector<P> n;
        for (int y = 0; y <= 280; ++y)
            for (int x = 0; x <= 220; ++x)
                n.push_back(geo::degrees({geo::cx + (x - 110) * 10000., geo::cy + (y - 140) * 10000.}));
        return n;
    }();
    double x = (point.x() - geo::cx) / 10000 + 110, y = (point.y() - geo::cy) / 10000 + 140;
    int i = int(y) * 221 + int(x);
    double tx = x - int(x), ty = y - int(y);
    return (nodes[i] * (1 - tx) + nodes[i + 1] * tx) * (1 - ty) +
           (nodes[i + 221] * (1 - tx) + nodes[i + 222] * tx) * ty;
}
int cellAt(P pos) {
    if (!geo::within(pos))
        return -1;
    auto ll = fastGeo(pos);
    int x = int((ll.x() + 33) * 60), y = int((84 - ll.y()) * 60);
    return x >= 0 && y >= 0 && x < geo::width && y < geo::height ? y * geo::width + x : -1;
}
} // namespace
int Terrain::cityHeight(P ll, int fallback, int *coverClass) const {
    const auto hit = reliefCells.constFind(int(std::floor(ll.x() * 8)) * 1000 + int(std::floor(ll.y() * 8)));
    if (hit == reliefCells.cend())
        return fallback;
    int best = -1;
    double x = 0, y = 0, limit = 1;
    for (int id : hit.value()) {
        const auto &r = reliefWindows[id];
        if (!r.contains(ll))
            continue;
        double u = (ll.x() - r.left()) / r.width(), v = (r.bottom() - ll.y()) / r.height();
        double edge = std::max(std::abs(u - .5), std::abs(v - .5));
        if (edge < limit) {
            best = id;
            limit = edge;
            x = clamp(u * 256 - .5, 0., 255.);
            y = clamp(v * 256 - .5, 0., 255.);
        }
    }
    if (best < 0)
        return fallback;
    if (coverClass) {
        // Reuse the same winning window as the COP30 interpolation. Cover is
        // categorical. Interpolating class numbers would invent land types.
        int col = clamp(int((x + .5) * 96. / 256.), 0, 95), row = clamp(int((y + .5) * 96. / 256.), 0, 95);
        *coverClass = quint8(cityCover.constData()[(best * 96 + row) * 96 + col]);
    }
    int xi = std::min(254, int(x)), yi = std::min(254, int(y));
    auto data = cityDEM.ptr + 2 * (best * 65536 + yi * 256 + xi);
    auto sample = [data](int i) { return qFromLittleEndian<qint16>(data + 2 * i); };
    x -= xi;
    y -= yi;
    return qRound((sample(0) * (1 - x) + sample(1) * x) * (1 - y) +
                  (sample(256) * (1 - x) + sample(257) * x) * y);
}
Land Terrain::land(P p, int step) const {
    if (!geo::polishGrid(p)) {
        int i = cellAt(p);
        if (i < 0)
            return {.water = 1};
        Land l;
        l.type = globalCover.ptr[i];
        l.z = cityHeight(fastGeo(p), qFromLittleEndian<qint16>(globalDEM.ptr + 2 * i), &l.type);
        l.tree = l.type == 10;
        l.crop = l.type == 40;
        l.water = l.type == 80 || (!l.type && l.z <= 0);
        l.built = l.type == 50;
        l.grass = l.type == 30;
        l.marsh = l.type == 90;
        return l;
    }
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
QImage Terrain::render(QSize size, P origin, double mpp, double tilt, int layer, bool settled,
                       bool continental, double eastScale) const {
    QImage out(size, QImage::Format_RGB32);
    // The full continent uses a lower resolution source away from the original
    // Poland surface. It remains at the correct geographic position at every zoom.
    if (continental &&
        (mpp >= 1500 || !geo::polishGrid(origin) ||
         !geo::polishGrid(origin + P(size.width() * mpp / eastScale, -size.height() * mpp / tilt)))) {
        if (mpp < 12.) {
            // Interpolate at survey scale, keeping streets and silhouettes crisp.
            const double pitch = 24.;
            auto field = render({int(std::ceil(size.width() * mpp / pitch)) + 3,
                                 int(std::ceil(size.height() * mpp / pitch)) + 3},
                                origin - P(pitch / eastScale, -pitch / tilt), pitch, tilt, layer, settled,
                                true, eastScale);
            QPainter p(&out);
            p.setRenderHint(QPainter::SmoothPixmapTransform);
            p.drawImage(QRectF(-1.5 * pitch / mpp, -1.5 * pitch / mpp, field.width() * pitch / mpp,
                               field.height() * pitch / mpp),
                        field);
            return out;
        }
        const int W = geo::width, H = geo::height;
        auto raw = reinterpret_cast<QRgb *>(out.bits());
        const int pixelWidth = size.width(), pixelHeight = size.height();
        auto elevation = [&](int i) { return int(qFromLittleEndian<qint16>(globalDEM.ptr + 2 * i)); };
#pragma omp parallel for num_threads(5)
        for (int y = 0; y < pixelHeight; y++) {
            for (int x = 0; x < pixelWidth; x++) {
                P loc = origin + P(x * mpp / eastScale, -y * mpp / tilt);
                const int idx = y * pixelWidth + x;
                int i = cellAt(loc);
                if (i < 0) {
                    raw[idx] = qRgb(17, 44, 59);
                    continue;
                }
                int spread = clamp(int(mpp / 3000), 1, 8);
                int h = elevation(i), code = globalCover.ptr[i];
                int x0 = i % W, y0 = i / W;
                int gx = elevation(y0 * W + std::min(W - 1, x0 + spread)) -
                         elevation(y0 * W + std::max(0, x0 - spread));
                int gy = elevation(std::min(H - 1, y0 + spread) * W + x0) -
                         elevation(std::max(0, y0 - spread) * W + x0);
                if (geo::polishGrid(loc) && mpp < 1500) {
                    auto l = land(loc, mpp > 350 ? 32 : mpp > 90 ? 4 : 1);
                    code = l.type         ? l.type
                           : l.water > .5 ? 80
                           : l.tree > .5  ? 10
                           : l.crop > .5  ? 40
                           : l.built > .5 ? 50
                                          : 30;
                    h = l.z;
                }
                if (mpp < 225 && !geo::polishGrid(loc)) {
                    auto ll = fastGeo(loc);
                    int local = cityHeight(ll, -32000, &code);
                    if (local != -32000) {
                        double d = std::max(32., mpp);
                        auto xstep = P(d / (geo::my * std::max(.12, std::cos(ll.y() * .01745329252))), 0);
                        auto ystep = P(0, d / geo::my);
                        gx = cityHeight(ll + xstep, local) - cityHeight(ll - xstep, local);
                        gy = cityHeight(ll - ystep, local) - cityHeight(ll + ystep, local);
                        gx = qRound(gx * 9.);
                        gy = qRound(gy * 9.);
                        h = local;
                    }
                }
                bool isSea = code == 80 || (!code && h <= 0);
                double shade = .995 + .29 * std::tanh(double(gx + gy) / (420 * std::sqrt(double(spread))));
                uint32_t mix = uint32_t(qint64(loc.x() / std::max(.75, mpp))) * 0x9e3779b9u;
                mix ^= uint32_t(qint64(loc.y() / std::max(.75, mpp))) * 0xd6e8feb9u;
                mix = (mix ^ (mix >> 16)) * 0x85ebca6bu;
                shade += (double(mix >> 24) / 255 - .5) * (mpp < 8 ? .06 : .036);
                double peak = clamp((h - 700.) / 3600., 0., 1.);
                double r = 154, g = 171, b = 124;
                switch (code) {
                case 10:
                    r = 66;
                    g = 118;
                    b = 93;
                    break;
                case 20:
                    r = 161;
                    g = 155;
                    b = 102;
                    break;
                case 40:
                    r = 195;
                    g = 180;
                    b = 116;
                    break;
                case 50:
                    if (settled) {
                        r = 187;
                        g = 174;
                        b = 155;
                    }
                    break;
                case 60:
                    r = 215;
                    g = 183;
                    b = 134;
                    break;
                case 70:
                    r = 230;
                    g = 235;
                    b = 229;
                    break;
                case 90:
                case 95:
                    r = 79;
                    g = 151;
                    b = 133;
                    break;
                case 100:
                    r = 158;
                    g = 157;
                    b = 122;
                    break;
                }
                if (layer == 1) {
                    double v = clamp((h + 50.) / 2250, 0., 1.);
                    r = 82 + 132 * v;
                    g = 139 + 52 * v;
                    b = 114 + 12 * v;
                } else if (layer == 2) {
                    r = code == 40 ? 247 : code == 10 ? 33 : 118;
                    g = code == 40 ? 198 : code == 10 ? 113 : 135;
                    b = code == 40 ? 72 : code == 10 ? 74 : 112;
                } else if (layer == 3) {
                    r = 103;
                    g = 130;
                    b = 119;
                }
                double snow = peak * peak * .84;
                r += snow * (239 - r);
                g += snow * (240 - g);
                b += snow * (237 - b);
                if (isSea) {
                    double deep = clamp(-h / 4300., 0., 1.);
                    r = 55 - 30 * deep;
                    g = 125 - 55 * deep;
                    b = 149 - 56 * deep;
                    shade = 1 + (shade - 1) * .34;
                }
                double margin = std::min(
                    {(x0 + .5) / 220., (W - .5 - x0) / 220., (y0 + .5) / 175., (H - .5 - y0) / 175., 1.});
                double feather = margin * margin * (3 - 2 * margin);
                auto channel = [&](double value, int background) {
                    return clamp(int(background + (value * shade - background) * feather), 0, 255);
                };
                raw[idx] = qRgb(channel(r, 17), channel(g, 44), channel(b, 59));
            }
        }
        return out;
    }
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
            double fade = continental ? 1. : clamp(margin / 54000., 0., 1.);
            fade = fade * fade * (3. - 2. * fade);
            auto mix = [&](double v, double sea) { return int(channel(v, sea) * fade + sea * (1 - fade)); };
            dest[y * w + x] = qRgb(mix(r, 48), mix(g, 111), mix(blue, 140));
        }
    }
    return out;
}
