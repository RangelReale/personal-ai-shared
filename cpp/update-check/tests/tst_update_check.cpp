// The pure parts of update-check, driven by spec/update-check/vectors/*.json, plus a few cases
// the vectors cannot express.
#include "shared/update_check.h"

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTest>

using namespace shared::update_check;

namespace {

QJsonArray loadCases(const char* file) {
    QFile f(QStringLiteral(SPEC_DIR "/vectors/") + QLatin1StringView(file));
    if (!f.open(QIODevice::ReadOnly)) {
        qFatal("cannot open %s", qPrintable(f.fileName()));
    }
    const QJsonArray cases = QJsonDocument::fromJson(f.readAll()).object().value(u"cases").toArray();
    if (cases.isEmpty()) {
        qFatal("no cases in %s", qPrintable(f.fileName()));
    }
    return cases;
}

QDateTime time(const QJsonValue& v) {
    return v.isString() ? QDateTime::fromString(v.toString(), Qt::ISODate) : QDateTime();
}

State state(const QJsonObject& o) {
    State s;
    s.enabled = o.value(u"enabled").toBool(true);
    s.lastCheck = time(o.value(u"last_check"));
    s.skippedVersion = o.value(u"skipped_version").toString();
    return s;
}

Trigger trigger(const QJsonValue& v) {
    return v.toString() == u"manual" ? Trigger::Manual : Trigger::Automatic;
}

// Manifests are built from objects: moc cannot parse multi-line raw string literals.
QByteArray toJson(const QJsonObject& o) { return QJsonDocument(o).toJson(); }

// Each data row carries the case as JSON text.
void addRows(const char* file) {
    QTest::addColumn<QByteArray>("json");
    for (const QJsonValue& c : loadCases(file)) {
        const QJsonObject o = c.toObject();
        QTest::newRow(qPrintable(o.value(u"name").toString()))
            << QJsonDocument(o).toJson(QJsonDocument::Compact);
    }
}

}  // namespace

class TestUpdateCheck : public QObject {
    Q_OBJECT

private slots:
    void changelogVectors_data() { addRows("changelog.json"); }
    void changelogVectors() {
        QFETCH(QByteArray, json);
        const QJsonObject c = QJsonDocument::fromJson(json).object();
        const auto got = parseChangelog(c.value(u"markdown").toString().toUtf8());
        const QJsonArray expected = c.value(u"expected").toArray();
        QCOMPARE(got.size(), expected.size());
        for (qsizetype i = 0; i < got.size(); ++i) {
            const QJsonObject e = expected.at(i).toObject();
            QCOMPARE(got.at(i).version, e.value(u"version").toString());
            QCOMPARE(got.at(i).date,
                     QDate::fromString(e.value(u"date").toString(), Qt::ISODate));
            QCOMPARE(got.at(i).notes, e.value(u"notes").toString());
        }
    }

    void sinceVectors_data() { addRows("since.json"); }
    void sinceVectors() {
        QFETCH(QByteArray, json);
        const QJsonObject c = QJsonDocument::fromJson(json).object();
        QList<Release> changelog;
        for (const QJsonValue& version : c.value(u"changelog").toArray()) {
            changelog.append({version.toString(), {}, QStringLiteral("text")});
        }
        const QJsonObject u = c.value(u"update").toObject();
        Update update;
        update.version = u.value(u"version").toString();
        update.notes = u.value(u"notes").toString();
        QJsonArray got;
        for (const Release& r : releasesSince(changelog, c.value(u"current").toString(), update)) {
            got.append(r.version);
        }
        QCOMPARE(got, c.value(u"expected").toArray());
    }

    void changelogAddress() {
        QCOMPARE(changelogUrl(u"owner", u"app"),
                 QUrl("https://raw.githubusercontent.com/owner/app/HEAD/CHANGELOG.md"));
    }

    void compareVectors_data() { addRows("compare.json"); }
    void compareVectors() {
        QFETCH(QByteArray, json);
        const QJsonObject c = QJsonDocument::fromJson(json).object();
        const auto got = compareVersions(c.value(u"a").toString(), c.value(u"b").toString());
        const QJsonValue expected = c.value(u"expected");
        if (expected.isNull()) {
            QVERIFY2(!got.has_value(), "expected invalid");
        } else {
            QVERIFY2(got.has_value(), "expected a comparison");
            QCOMPARE(*got, expected.toInt());
            // Antisymmetric.
            const auto back = compareVersions(c.value(u"b").toString(), c.value(u"a").toString());
            QVERIFY(back.has_value());
            QCOMPARE(*back, -expected.toInt());
        }
    }

    void manifestVectors_data() { addRows("manifest.json"); }
    void manifestVectors() {
        QFETCH(QByteArray, json);
        const QJsonObject c = QJsonDocument::fromJson(json).object();
        QString error;
        const auto m = parseManifest(c.value(u"raw").toString().toUtf8(), &error);
        if (!c.value(u"valid").toBool()) {
            QVERIFY2(!m.has_value(), "expected the manifest to be refused");
            QVERIFY(!error.isEmpty());
            return;
        }
        QVERIFY2(m.has_value(), qPrintable(error));
        QCOMPARE(m->version, c.value(u"version").toString());
        QCOMPARE(m->url, QUrl(c.value(u"url").toString()));
        QCOMPARE(m->notes, c.value(u"notes").toString());
        QStringList keys;
        for (const auto& [key, asset] : m->assets) {
            keys.append(key);
        }
        QStringList expected;
        for (const QJsonValue& k : c.value(u"asset_keys").toArray()) {
            expected.append(k.toString());
        }
        QCOMPARE(keys, expected);
    }

    void assetVectors_data() { addRows("asset.json"); }
    void assetVectors() {
        QFETCH(QByteArray, json);
        const QJsonObject c = QJsonDocument::fromJson(json).object();
        QJsonObject manifest{{"schema", 1}, {"version", "1.0.0"}, {"url", "https://e.com/r"},
                             {"assets", c.value(u"assets")}};
        const auto m = parseManifest(QJsonDocument(manifest).toJson());
        QVERIFY(m.has_value());
        const Platform p{c.value(u"os").toString(), c.value(u"arch").toString()};
        const auto asset = findAsset(*m, p);
        const QJsonValue expected = c.value(u"expected");
        if (expected.isNull()) {
            QVERIFY2(!asset.has_value(), qPrintable(asset ? asset->key : QString()));
        } else {
            QVERIFY(asset.has_value());
            QCOMPARE(asset->key, expected.toString());
        }
    }

    void dueVectors_data() { addRows("due.json"); }
    void dueVectors() {
        QFETCH(QByteArray, json);
        const QJsonObject c = QJsonDocument::fromJson(json).object();
        QCOMPARE(isDue(state(c.value(u"state").toObject()), time(c.value(u"now")),
                       trigger(c.value(u"trigger"))),
                 c.value(u"expected").toBool());
    }

    void evaluateVectors_data() { addRows("evaluate.json"); }
    void evaluateVectors() {
        QFETCH(QByteArray, json);
        const QJsonObject c = QJsonDocument::fromJson(json).object();
        const auto m = parseManifest(QJsonDocument(c.value(u"manifest").toObject()).toJson());
        QVERIFY(m.has_value());
        const Platform p{c.value(u"os").toString(), c.value(u"arch").toString()};
        const auto update = evaluate(*m, c.value(u"current").toString(),
                                     state(c.value(u"state").toObject()),
                                     trigger(c.value(u"trigger")), p);
        const QJsonValue expected = c.value(u"expected");
        if (expected.isNull()) {
            QVERIFY2(!update.has_value(), qPrintable(update ? update->version : QString()));
            return;
        }
        QVERIFY(update.has_value());
        const QJsonObject e = expected.toObject();
        QCOMPARE(update->version, e.value(u"version").toString());
        QCOMPARE(update->url, QUrl(e.value(u"url").toString()));
        if (e.value(u"asset_key").isNull()) {
            QVERIFY(!update->asset.has_value());
        } else {
            QVERIFY(update->asset.has_value());
            QCOMPARE(update->asset->key, e.value(u"asset_key").toString());
        }
    }

    // Beyond the vectors.

    void manifestFieldsCopied() {
        const auto m = parseManifest(toJson({
            {"schema", 1},
            {"version", "1.4.0"},
            {"tag", "v1.4.0"},
            {"published", "2026-11-27T12:00:00Z"},
            {"notes", "n"},
            {"url", "https://e.com/r"},
            {"assets", QJsonObject{{"windows-x86_64", QJsonObject{
                {"name", "app-1.4.0-win64.exe"},
                {"url", "https://e.com/w"},
                {"sha256", "ABCDEF" + QString(58, u'0')},
                {"size", 123}}}}},
        }));
        QVERIFY(m.has_value());
        QCOMPARE(m->tag, QStringLiteral("v1.4.0"));
        QCOMPARE(m->published, QDateTime(QDate(2026, 11, 27), QTime(12, 0), QTimeZone::UTC));
        const Asset& a = m->assets.at(QStringLiteral("windows-x86_64"));
        QCOMPARE(a.name, QStringLiteral("app-1.4.0-win64.exe"));
        QCOMPARE(a.size, qint64(123));
        QCOMPARE(a.sha256,
                 QStringLiteral("abcdef0000000000000000000000000000000000000000000000000000000000"));
    }

    void manifestUrlForRepository() {
        QCOMPARE(manifestUrl(u"RangelReale", u"favdir"),
                 QUrl("https://github.com/RangelReale/favdir/releases/latest/download/update.json"));
    }

    void currentPlatformIsKnown() {
        const Platform p = currentPlatform();
        QVERIFY(QStringList({"windows", "macos", "linux"}).contains(p.os));
        QVERIFY(!p.arch.isEmpty());
        qInfo() << "platform" << p.os << p.arch;
    }

    // favdir's release files, as release-publish.yml names their keys.
    void favdirAssets() {
        const auto m = parseManifest(toJson({
            {"schema", 1},
            {"version", "1.1.0"},
            {"url", "https://e.com/r"},
            {"assets", QJsonObject{
                {"windows-x86_64", QJsonObject{{"name", "favdir-1.1.0-win64.exe"}, {"url", "https://e.com/w"}}},
                {"macos", QJsonObject{{"name", "favdir-1.1.0-macos.dmg"}, {"url", "https://e.com/m"}}}}},
        }));
        QVERIFY(m.has_value());
        QCOMPARE(findAsset(*m, {"windows", "x86_64"})->name, QStringLiteral("favdir-1.1.0-win64.exe"));
        QCOMPARE(findAsset(*m, {"macos", "aarch64"})->name, QStringLiteral("favdir-1.1.0-macos.dmg"));
        QCOMPARE(findAsset(*m, {"macos", "x86_64"})->name, QStringLiteral("favdir-1.1.0-macos.dmg"));
        QVERIFY(!findAsset(*m, {"windows", "aarch64"}).has_value());
    }
};

QTEST_GUILESS_MAIN(TestUpdateCheck)
#include "tst_update_check.moc"
