"""log_event_parser 单测。"""

from __future__ import annotations

from unittest import TestCase

from app.services.log_event_parser import LogEventKind, parse_log_line


class LogEventParserTest(TestCase):
    def test_bridge_event(self) -> None:
        raw = (
            "2026-06-14 02:45:50.622 INFO  [12452] [WuLiangYeProcess::onBridgeDataChanged@710] "
            "[WuLiangYe] PLC信号桥收到 1, 触发所有相机"
        )
        ev = parse_log_line(raw)
        self.assertEqual(ev.kind, LogEventKind.BRIDGE)
        self.assertEqual(ev.payload["scan_pass"], 1)

    def test_receive_image(self) -> None:
        raw = (
            "2026-06-14 02:45:50.773 DEBUG [12452] [CameraData::setReceiveImage@319] "
            "相机 DA8352810, 物料 3334, 触发->收图 151ms"
        )
        ev = parse_log_line(raw)
        self.assertEqual(ev.kind, LogEventKind.RECEIVE_IMAGE)
        self.assertEqual(ev.payload["trigger_id"], 3334)
        self.assertEqual(ev.payload["latency_trigger_to_receive_ms"], 151)

    def test_yolo_infer_end(self) -> None:
        raw = (
            "2026-06-14 02:45:51.516 INFO  [9400] [YOLODetector::doWork@278] "
            "深度学习接口推理结束, outDefectListSize = 4, 耗时ms = 741"
        )
        ev = parse_log_line(raw)
        self.assertEqual(ev.kind, LogEventKind.YOLO_INFER_END)
        self.assertEqual(ev.payload["yolo_infer_ms"], 741)
