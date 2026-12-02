# Documentation

Welcome. This project gives Godot developers the networking tools needed for large, dedicated-server games.

**New here? Start with these, in order:**

1. [Motivation](motivation.md): why the project exists and what problem it solves.
2. [Concepts explained simply](concepts.md): the networking terms used everywhere else.
3. [Getting started](getting-started.md): how to use the project (and what is available today). To connect a Godot project to a server, read [Using the client in Godot](guides/using-the-client-in-godot.md).
4. [Architecture](architecture.md): how the pieces fit together, and the [core library reference](reference/core.md), [relevancy reference](reference/relevancy.md), [replicated state reference](reference/replicated-state.md) and [networking reference](reference/networking.md). To describe your entities once in a file and generate the server's C++ and the client's GDScript from it, read the guide [Describe your entities once](guides/describe-your-entities-once.md) and the [schema file reference](reference/schema-file.md).
5. A whole game on top of it: the [snake example](../examples/snake/README.md), a server with a Godot client, and the [gaps we found while writing it](known-gaps.md).
6. [Roadmap](roadmap.md): what is planned and in what order. [Benchmarks](benchmarks.md): measured numbers, conditions and how to reproduce them.
7. [Architecture decision records](adr/README.md): why important choices were made.

The documentation is written in layers: quick start first, then tutorials by task, then concepts, then
technical reference. You never need the deep layers to get started.
