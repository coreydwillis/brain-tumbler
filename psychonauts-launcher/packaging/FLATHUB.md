# Testing the Flathub package

The local Flatpak Builder manifest uses the repository checkout. From a clean checkout run

    flatpak install --user flathub org.flatpak.Builder
    flatpak run --command=flatpak-builder org.flatpak.Builder --user --install-deps-from=flathub --install --force-clean ../build-psychonauts-launcher packaging/io.github.coreydwillis.PsychonautsLauncher.json
    flatpak run io.github.coreydwillis.PsychonautsLauncher

## Before a Flathub submission

The JSON manifest in this repository was generated with AI for local builds and CI. Flathub prohibits AI-generated and AI-assisted manifests, including edited versions. A human maintainer must write a separate manifest independently, author all submission and review messages personally and disclose the affected parts and approximate extent of AI-generated application code, packaging, documentation and other material. See the [generative AI policy](https://docs.flathub.org/docs/for-app-authors/requirements#generative-ai-policy).

Flathub works out the repository URL from the application ID, so it has to end in `brain-tumbler`. Check it, and review sandbox permissions. Test the independently prepared build under Wayland and X11, including game-folder access, updates and help links. Run the Flathub linter and review the exported package before submission.

## Without Flathub

The website has its own [update source](../../docs/developer-guide.md#updates-on-linux), so app stores such as Bazaar can install and update the app. Flathub would add two things: people could find it in a search before installing it, and the 32-bit files would come with it.

[Bazzite Bazaar](https://docs.bazzite.gg/Installing_and_Managing_Software/Flatpak/) uses Flathub. Follow the [requirements](https://docs.flathub.org/docs/for-app-authors/requirements) and [submission procedure](https://docs.flathub.org/docs/for-app-authors/submission).
