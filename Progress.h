#pragma once
#include <QByteArray>
#include <QRegularExpression>
#include <QVariantMap>

// Legendary 0.21.x reports compressed network bytes in MiB and raw speed in MiB/s.
inline bool readEpicDownloadLines(QByteArray &pending, const QByteArray &chunk, QVariantMap &state) {
    pending += chunk;
    pending.replace('\r', '\n');
    static const QRegularExpression metric(
        R"((Download size:|Progress:|Downloaded:|\+ Download\s+-)\s*([0-9]+(?:\.[0-9]+)?)\s*(MiB/s|MiB|%))");
    bool changed = false;
    qsizetype end;
    while ((end = pending.indexOf('\n')) >= 0) {
        const auto match = metric.match(QString::fromUtf8(pending.constData(), end));
        pending.remove(0, end + 1);
        if (!match.hasMatch()) continue;
        const auto label = match.captured(1);
        const double number = match.captured(2).toDouble();
        QString key;
        double value = number * 1048576.0;
        if (label == "Progress:") { key = "percent"; value = qBound(0.0, number, 99.99); }
        else if (label == "Download size:") key = "total";
        else if (label == "Downloaded:") key = "received";
        else key = "speed";
        if (!state.contains(key) || state.value(key).toDouble() != value) {
            state.insert(key,value);
            changed = true;
        }
    }
    if (pending.size() > 65536) pending.clear();
    return changed;
}
