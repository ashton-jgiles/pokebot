# The Deck screen

`ui/src/features/decks/Decks.tsx` and `ui/src/features/decks/decklist.ts`: writing a deck by pasting a list, editing it or searching for cards,
seeing whether it's legal and ready as it changes, importing the cards it lacks, and saving it.

## The decks

On the left, every deck (yours, then data's) with its check from `decks`: legal or not, how many of its cards
are ready, and how many printings aren't imported yet. Clicking one opens its text with `deck`. A deck opened
from data is saved as one of your own, never over data's; **New deck** starts an empty one.

## Writing the list

The text is a list in TCG Live's export format, which can be pasted whole. Beside it, the cards read from it,
each with **−** and **+**: a count changed there rewrites its line, and at 0 takes the line away. **Search**
on the right looks up the Standard catalog by any part of a name, with one kind kept if chosen; each result says
whether the engine can play it (and if by translation), and **Add** adds its newest printing, or the one chosen
from its printings, as a new line or one more of a line already there. A `Total Cards:` line is kept up to date
by these edits; text typed is left as typed.

If some Standard sets aren't downloaded yet, the search says which, and **Download the sets** asks TCGdex for
them, a request a set. Nothing goes to TCGdex unless asked.

## The check

A quarter of a second after the text stops changing, it's checked with `check_deck`, and only the latest answer
is shown:
- **Legal in Standard** or **Not legal**, with each line that can't be read (by its number) and each rule broken;
  when some sets aren't downloaded, printings outside them aren't judged, and it says so.
- How many cards are ready to play, and how many of them by translation, with what each card that isn't ready
  still needs.
- The printings not imported yet, marked in the list too, and **Import**, which imports them with
  `import_cards`. If it works, the engine's cards are swapped (a game being watched keeps its own), the check
  runs again and the decks are listed again; if any card fails, nothing changes and the failures are named.

## Saving

**Save** writes the text, as it is, to your decks under the name given, after checking the name as the engine
does. Replacing a deck of yours asks first. A deck can be saved illegal or not ready; Watch refuses to start a
game with it, naming the problems. After a save the decks are listed again, so Watch offers the new deck at once.

## `decklist.ts`

The editing, kept apart from React so it can be tested: `cardLines(text)` reads the lines a decklist reads
(a count, a name of any words, a set code and a number), each with its line number; `setCount(text, line,
count)` and `addCard(text, {name, id})` edit the text, keeping its other lines, its line endings and its
`Total Cards:` line right; `deckNameProblem(name)` says what's wrong with a name, as the engine would refuse it.

## Tests

`ui/src/features/decks/decklist.test.ts`, run with `npm test` in `ui/`: an export read with names of several words and the other
lines left; lines with a bad count, number or set code not read; a count changed and the total with it, and a
line taken away at 0; a card added before the total, or one more of a printing already there; Windows line
endings kept; and names refused as the engine refuses them.
