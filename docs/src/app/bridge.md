# `src/app/bridge` — between the window and the session

**Files:** [`src/app/bridge.hpp`](../../../src/app/bridge.hpp), [`src/app/bridge.cpp`](../../../src/app/bridge.cpp)
**Library:** `pokebot_lib` · **Namespace:** `pokebot::app`

The second part of D1 (see the [roadmap](../../roadmap.md#d-the-client-and-the-deck-lab)). The UI calls one
function, `pokebot(request)`, which returns a promise of the reply. The bridge takes those calls from the
window and hands them to the protocol's [session](../protocol/session.md) one at a time, on a thread of its
own, so the window never waits on a search. It knows nothing of webview, so it's tested without a window.

```cpp
using Reply = std::function<void(const std::string& call, int status, const std::string& result)>;

Bridge(protocol::Session& session, Reply reply);
void request(const std::string& call, const std::string& arguments);
void close();

std::string json_text(const protocol::Json& value);
```

`request` takes webview's call id and the call's arguments as a JSON array. `reply` gets the same call id, a
status (0 resolves the UI's promise, anything else rejects it) and the result as JSON text. It's called from
the bridge's thread, or from the window's for `stop` and for calls the bridge refuses, so it must be safe to
call from either; webview's `resolve` is. The session must outlive the bridge.

## Calls

- **One request a call.** The arguments must be an array of one value. Anything else is refused at once, with
  status 1 and a message. A value that isn't a request object is still the session's to answer, with an
  error under `"ok": false`.
- **In order.** Requests are queued and answered one at a time, in the order they came, each with status 0
  and the session's reply (which has `"ok": false` and an `error` if the request was wrong).
- **`stop` skips the queue.** `{"type": "stop"}` calls the session's `stop()` at once and is answered at once,
  with its `id` and `"ok": true`, so a running analysis ends with what it has. A stop with nothing running
  changes nothing: each analysis starts with its stop flag cleared.
- **Messages.** What the session sends on its own (events, `analysis`) goes through the session's callback,
  not the bridge; the app hands each to the window's thread, as webview's `resolve` does with replies, so a
  request's messages reach the UI before its reply.

## Closing

`close()` drops the requests still queued, takes no more, and waits for the one being answered. While it
waits it keeps asking the session to stop, so a running analysis ends at once and an `advance` after the
action under way; agents playing against a person in `new_game` or `act` aren't stopped, and are waited for.
The destructor closes. `json_text` writes JSON on one line, with any
invalid UTF-8 replaced rather than thrown.

## Testing

[`tests/test_app_bridge.cpp`](../../../tests/test_app_bridge.cpp), tag `[app]`, with a stand-in for the window
that records every answer and message: requests answered in order with their ids; calls that aren't one
request refused; a game's messages before its answer; `stop` ending a running analysis ahead of the queue;
and closing ending an analysis, dropping what's queued and taking nothing more.
