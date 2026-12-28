"""History, context and the tool-calling loop."""
import json

from . import intents, nemotron, personality, tool_manager

class Conversation:
    def __init__(self) -> None:
        self.history: list[dict] = []

    async def reply(self, text: str, emit, transport=None, confirm=None) -> None:
        if done := await intents.handle(text, confirm):
            await emit({"type": "delta", "text": done})
            self.history += [{"role": "user", "content": text}, {"role": "assistant", "content": done}]
            return
        messages = [{"role": "system", "content": personality.system_prompt()},
                    *self.history[-20:], {"role": "user", "content": text}]
        for _ in range(4):
            answer, calls = "", {}
            async for delta in nemotron.stream(messages, tool_manager.schemas(), transport):
                if piece := delta.get("content"):
                    answer += piece
                    await emit({"type": "delta", "text": piece})
                for part in delta.get("tool_calls") or []:
                    call = calls.setdefault(part["index"], {"id": "", "type": "function", "function": {"name": "", "arguments": ""}})
                    call["id"] += part.get("id") or ""
                    for key, value in (part.get("function") or {}).items():
                        call["function"][key] += value or ""
            if not calls:
                if not answer:
                    raise RuntimeError("empty answer")
                self.history += [{"role": "user", "content": text}, {"role": "assistant", "content": answer}]
                return
            messages.append({"role": "assistant", "content": answer, "tool_calls": list(calls.values())})
            for call in calls.values():
                name = call["function"]["name"]
                await emit({"type": "tool", "name": name})
                try:
                    args = json.loads(call["function"]["arguments"] or "{}")
                except ValueError:
                    args = {}
                result = await tool_manager.run_async(name, args if isinstance(args, dict) else {}, confirm, text)
                messages.append({"role": "tool", "tool_call_id": call["id"], "content": result})
        raise RuntimeError("too many tool calls")
