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

QS means quality assurance. The addresses of the computers with Ollama are in the
project instructions, not here, because this file is public.

`GET /api/tags` lists the models. Set `num_ctx` so that the whole input fits,
because Ollama cuts off longer input without an error. Local models report many
bugs that do not exist, so check each finding against the code first.
