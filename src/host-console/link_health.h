#pragma once
#include <QtCore>

// A window of observations, not a packet-loss estimate. Local time controls
// expiry, the remote timestamp only identifies duplicate or restarted reports.
class LinkHealth {
    struct Sample {
        qint64 at, stamp, sent, ack, uptime;
        int pid;
        double drop, queue, decode, received, shown;
    };
    QList<Sample> samples;

public:
    struct Report { QString summary, advice; };
    Report update(bool up, const QJsonObject& state, const QJsonObject& peer, const QJsonObject& media) {
        if (!up || peer.isEmpty()) {
            samples.clear();
            return {up ? "等待主控端回报" : "等待设备连接", "串流后显示最近 60 秒的丢帧、排队和解码情况。"};
        }
        const Sample now{state["updated_unix_ms"].toInteger(),peer["updated_unix_ms"].toInteger(),
            peer["udp_probe_sent"].toInteger(),peer["udp_probe_ack"].toInteger(),
            state["connected_seconds"].toInteger(),peer["pid"].toInt(),
            media["network_frame_drop_percent"].toDouble(),media["queue_ms"].toDouble(),
            media["decode_ms"].toDouble(),media["received_fps"].toDouble(),media["fps"].toDouble()};
        if (!samples.isEmpty()) {
            const auto &last = samples.last();
            if (now.pid != last.pid || now.stamp < last.stamp || now.sent < last.sent || now.ack < last.ack ||
                now.at < last.at || now.uptime < last.uptime || now.at-last.at > 6500) samples.clear();
        }
        while (!samples.isEmpty() && now.at - samples.first().at > 60000) samples.removeFirst();
        if (samples.isEmpty() || now.stamp != samples.last().stamp) samples.append(now);
        if (state["transport"] == "tcp_fallback")
            return {"正在使用 TCP 中转媒体", "UDP 暂不可用，可能出现等待。请核对 UDP 端口，或重新导入邀请测试另一条线路。"};
        if (now.received <= 0)
            return {"隧道已连接，等待画面", "开始串流后再判断画面质量。UDP 小包应答只能说明回程可用。"};
        double peakDrop = 0, peakQueue = 0, peakDecode = 0;
        int count = 0, loss = 0, slow = 0;
        for (const auto &sample : std::as_const(samples)) {
            if (sample.received <= 0) continue;
            ++count;
            peakDrop = qMax(peakDrop, sample.drop);
            peakQueue = qMax(peakQueue, sample.queue);
            peakDecode = qMax(peakDecode, sample.decode);
            if (sample.drop > 2) ++loss;
            if (sample.queue > 30 || sample.decode > 1000.0 / sample.received ||
                (sample.shown > 0 && sample.shown < sample.received * .8)) ++slow;
        }
        QString title = QString("近 60 秒 · %1 次采样   |   丢帧峰值 %2%   排队 %3 ms   解码 %4 ms")
            .arg(count).arg(peakDrop,0,'f',1).arg(peakQueue,0,'f',1).arg(peakDecode,0,'f',1);
        QString advice;
        if (count < 3) advice = "正在积累样本，请移动画面，稍后查看建议。";
        else if (loss >= 2) advice = "多次出现网络丢帧。可在主控端降低码率，同一网络优先用局域网，跨网可重新测线路。";
        else if (slow >= 2) advice = "多次出现解码或显示跟不上。请在主控端检查硬件解码，或降低分辨率后再试。";
        else advice = "当前样本没有持续异常。若鼠标仍卡顿，请在出现卡顿时观察渲染帧率和丢帧。";
        return {title, advice};
    }
};
