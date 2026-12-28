"""Entry point: python -m backend.main"""
import logging
import uvicorn
from . import config

def main() -> None:
    logging.basicConfig(level=logging.INFO, format="%(asctime)s %(levelname)s %(name)s: %(message)s",
        handlers=[logging.StreamHandler(),
                  logging.FileHandler(config.ROOT / "logs" / "jarvis.log", encoding="utf-8")])
    if config.HOST not in ("127.0.0.1", "localhost"):
        raise SystemExit("JARVIS_HOST must stay local until dashboard login exists.")
    logging.getLogger("jarvis").info("Starting at http://%s:%s", config.HOST, config.PORT)
    uvicorn.run("backend.server:app", host=config.HOST, port=config.PORT)

if __name__ == "__main__":
    main()
