#include "core/Download.h"

#include <QCryptographicHash>
#include <QFile>
#include <QNetworkAccessManager>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

class TestDownload : public QObject
{
    Q_OBJECT

private:
    QTemporaryDir m_dir;
    QNetworkAccessManager m_network;
    QByteArray m_data;
    QUrl m_source;

    QString run(const QString &target, const Download::Expected &expected)
    {
        Download download(&m_network, m_source, target, expected);
        QSignalSpy finished(&download, &Download::finished);
        download.start();
        if (!finished.wait(10000))
            return QStringLiteral("timeout");
        return finished.first().first().toString();
    }

private slots:
    void initTestCase()
    {
        QVERIFY(m_dir.isValid());
        m_data = QByteArray(300000, 'x') + "end";
        QFile f(m_dir.filePath("source.bin"));
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write(m_data);
        f.close();
        m_source = QUrl::fromLocalFile(f.fileName());
    }

    void verified()
    {
        const QString sha = QCryptographicHash::hash(m_data, QCryptographicHash::Sha256).toHex();
        const QString target = m_dir.filePath("out/ok.bin");
        QCOMPARE(run(target, {m_data.size(), sha}), QString());
        QFile f(target);
        QVERIFY(f.open(QIODevice::ReadOnly));
        QCOMPARE(f.readAll(), m_data);
        QVERIFY(!QFile::exists(target + ".part"));
        QCOMPARE(Download::sha256Of(target), sha);
    }

    void unchecked()
    {
        QCOMPARE(run(m_dir.filePath("out/unchecked.bin"), {}), QString());
    }

    void badHash()
    {
        const QString target = m_dir.filePath("out/bad.bin");
        const QString error = run(target, {m_data.size(), QString(64, '0')});
        QVERIFY(error.contains("SHA-256"));
        QVERIFY(!QFile::exists(target));
        QVERIFY(!QFile::exists(target + ".part"));
    }

    void badSize()
    {
        const QString target = m_dir.filePath("out/size.bin");
        QVERIFY(!run(target, {m_data.size() + 1, {}}).isEmpty());
        QVERIFY(!QFile::exists(target));
    }
};

QTEST_GUILESS_MAIN(TestDownload)
#include "tst_download.moc"
