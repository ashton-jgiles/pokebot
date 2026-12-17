# `ui/src/protocol/protocol.ts` — the protocol, from the UI's side

**Files:** [`ui/src/protocol/protocol.ts`](../../ui/src/protocol.ts), [`ui/src/protocol/protocol.test.ts`](../../ui/src/protocol.test.ts)

The one module through which every screen talks to the engine (D1.3). It has TypeScript types for every
request, reply and message in the [session](../src/protocol/session.md) and its [views](../src/protocol/views.md),
written from those docs, and an `Engine` that sends requests and passes on messages.

```ts
const engine = connect(window);
const hello = await engine.send({ type: "hello" });
const stop = engine.listen((message) => { /* "action" and "analysis" messages */ });
```

## Sending

`send(request)` adds an `id` (1, 2, 3, ... for this engine) and calls `window.pokebot`, which the
[bridge](../src/app/bridge.md) answers. Its result is typed by the request's `type` (`Answers`), so
`send({ type: "decks" })` resolves with `{ decks: Deck[] }`. It rejects with an `EngineError` when the reply
has `"ok": false` (the engine's own error as its message), when the reply's `id` isn't the request's, or
when the reply isn't an object; and with the bridge's message when the bridge refused the call.

`raw(request)` sends anything as it is and resolves with whatever comes back, for the developer panel.

## Messages

`connect` sets `window.pokebot.receive`, where the app delivers what the session sends on its own.
`listen(listener)` gets every message with a `type` (`action` after each action of a game, `analysis` while
a search runs) until the function it returns is called. Anything without a `type` is dropped.

## Types

`Request` lists every request, and `Answers` their replies' fields; `Message` the two messages. A card is a
`CardRef` (`{id, name}`) or `null` when the viewer can't see it (`SeenCard`). Kinds (`phase`, `decision.kind`,
an action's `kind`, a card's `stage`) are left as strings, since the engine names them and the UI only shows
them; `EndedBy` and `AgentName` are spelled out, since the UI will choose by them. A `Viewer` is 0, 1 or
`"both"`; `Review` and `ReviewStep` are `review`'s reply. `DeckCheck`, `CatalogCard`, `CatalogState` and
`ImportReport` are the deck requests' replies, and a `Deck` from `decks` may carry its `check`.
`kProtocolVersion` is the version these types describe (4, with prepared agents and stoppable agent turns), for checking `hello`.

## Tests

`npm test` in `ui/`: requests numbered and replies resolved; an error reply rejecting with the engine's
error; a reply for another request, or one that isn't an object, rejected; a call the bridge refused passed
on; messages reaching every listener until it stops, and messages without a type dropped; `connect` without
the engine; and raw requests sent as they are.
