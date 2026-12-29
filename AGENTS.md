# Project guidance

## Efficient pull requests

- Batch small fixes, default changes and their tests into one work branch. Keep the pull request in draft until several useful items are ready for review.
- Run focused offline checks while developing. Start full platform builds once the combined commit is ready. A later push may cancel the build, so wait until changes are complete.
- Separate urgent fixes or changes requiring independent review. Record the reason when splitting work.
- Track issue claims and link each item to its pull request. Keep game files and secrets out of Git.
