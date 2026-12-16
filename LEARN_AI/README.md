# Tutor

Ask a question, test what you know and follow a lesson built around your answers. The topic map keeps connections between lessons.

[Illustrated guide](../guide.pdf) · [Screenshots](docs/assets/guide) · [Settings and files](docs/getting-started.md)

## Start

Run `./start.sh` from this folder and open <http://localhost:3000>. Use Node.js 22 or later. The first installation needs internet. An existing build starts directly. Restore the temporarily removed project notices before rebuilding.

## Connect a model

Open **Settings → Providers**. For Google or OpenRouter, add the matching API key.

For **Hack Club AI**, create a key at [Hack Club AI](https://ai.hackclub.com/). Choose **Add a provider → Custom endpoint → Use Hack Club AI proxy**. Check that the address is `https://ai.hackclub.com/proxy/v1` and **API key** is selected. Paste the key and click **Connect**.

For another compatible server, enter the full base URL including any path such as `/v1`. Choose **Keyless** or **API key**. If the server cannot list its models, enter their IDs separated by commas. Select the provider row to edit it later.

Choose the **Strong**, **Cheap** and **Vision** models under **Settings → Agent**. Use a test question before the exhibition. Keep keys, authentication files and the local data folder private.

## Try a lesson

Choose **Teach** and ask why a Wi-Fi signal changes when a person walks past. Answer the opening questions. Open the plan to see which ideas depend on one another. Accept the route or ask for a change.

Use **Practice** for a problem. Open **Home** to explore the topic map. To review short questions later, enable **Flashcards** in **Settings → Core plugins**.

[Lesson example](docs/booth/why-not-a-chatbot.md) · [Technical reference](docs/README.md)
