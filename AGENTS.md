# Rules for AI agents

## Bugs

- Create an issue on GitHub for each bug found.
- Create a test for each bug found.
- Reference the issue in each commit related to it.
- Call a local Ollama AI to perform a QS check, see below.

## Features

- Create an issue on GitHub for each feature.
- Create a test for each feature.
- Reference the issue in each commit related to the feature.
- Call a local Ollama AI to perform a QS check, see below.

## QS check

QS means quality assurance. The addresses of Ollama are private, and this file is
public, so never write them into the repository, an issue or a pull request. The
variable `OLLAMA_URLS` holds them, separated by blanks. On GitHub it is an Actions
secret, which the workflow "QS check" uses for each pull request. Where it is not
set, look in the project instructions.

`GET /api/tags` lists the models. Set `num_ctx` so that the whole input fits,
because Ollama cuts off longer input without an error. Local models report many
bugs that do not exist, so check each finding against the code first.
