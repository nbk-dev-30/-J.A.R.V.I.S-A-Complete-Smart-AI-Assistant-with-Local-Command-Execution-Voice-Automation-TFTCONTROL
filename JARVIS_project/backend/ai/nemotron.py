"""Streaming client for NVIDIA's OpenAI-compatible chat completions API."""
import json
import os
import logging
import time
import httpx

log = logging.getLogger('jarvis.ai')
_client = None  # reused, so each message skips a new TLS handshake

async def stream(messages: list, tools: list, transport=None):
    """Yield response deltas."""
    body = {"model": os.environ["NVIDIA_MODEL"], "messages": messages, "tools": tools, "stream": True,
            "temperature": float(os.getenv("NVIDIA_TEMPERATURE") or 0.6),
            "max_tokens": int(os.getenv("NVIDIA_MAX_TOKENS") or 1024),
            "chat_template_kwargs": {"enable_thinking": (os.getenv("NVIDIA_THINKING") or "").lower() == "true", "force_nonempty_content": True}}
    url = os.environ["NVIDIA_API_BASE_URL"].rstrip("/") + "/chat/completions"
    headers = {"Authorization": f"Bearer {os.getenv('NVIDIA_API_KEY', '')}"}
    global _client
    timeout = float(os.getenv("NVIDIA_TIMEOUT") or 90)
    if transport:
        client = httpx.AsyncClient(timeout=timeout, transport=transport)
    else:
        client = _client = _client or httpx.AsyncClient(timeout=timeout)
    started, first = time.monotonic(), True
    try:
        async with client.stream("POST", url, json=body, headers=headers) as response:
            response.raise_for_status()
            async for line in response.aiter_lines():
                if not line.startswith("data:") or line[5:].strip() == "[DONE]":
                    continue
                choices = json.loads(line[5:]).get("choices")
                if choices:
                    delta = choices[0].get("delta", {})
                    if first and (delta.get("content") or delta.get("tool_calls")):
                        log.info("First AI output after %.1f s", time.monotonic() - started)
                        first = False
                    yield delta
    finally:
        if transport:
            await client.aclose()
