"""Local "Hey Jarvis" detection with openWakeWord. Audio never leaves the laptop."""
import os
import numpy as np
import openwakeword
from openwakeword.model import Model


class WakeDetector:
    def __init__(self) -> None:
        try:  # newer openwakeword
            self.model = Model(wakeword_models=["hey_jarvis"], inference_framework="onnx")
        except TypeError:  # older releases take a model file path
            path = openwakeword.models["hey_jarvis"]["model_path"]
            self.model = Model(wakeword_model_paths=[path])
        self.threshold = float(os.getenv("WAKE_THRESHOLD") or 0.5)  # lower is more sensitive
        self.pending = b""

    def heard(self, pcm: bytes) -> bool:
        """Feed 16 kHz mono int16 audio."""
        self.pending += pcm
        while len(self.pending) >= 2560:  # 80 ms frames
            frame, self.pending = self.pending[:2560], self.pending[2560:]
            if max(self.model.predict(np.frombuffer(frame, np.int16)).values()) >= self.threshold:
                if hasattr(self.model, "reset"):
                    self.model.reset()
                self.pending = b""
                return True
        return False