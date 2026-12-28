"""Download the local voice model once (about 340 MB): python -m backend.voice.download_voice"""
import urllib.request

from .speech import MODEL_DIR, MODEL_FILES

URL = "https://github.com/thewh1teagle/kokoro-onnx/releases/download/model-files-v1.0/"

MODEL_DIR.mkdir(parents=True, exist_ok=True)
for name in MODEL_FILES:
    target = MODEL_DIR / name
    if target.exists():
        print(f"{name}: already downloaded")
        continue
    print(f"Downloading {name} ...")
    part = target.with_name(name + ".part")
    urllib.request.urlretrieve(URL + name, part)
    part.replace(target)
print("Voice model ready.")
