# SkinnyMC Nix packaging

The flake exposes `packages.<system>.skinnymc` (wrapped) and `skinnymc-unwrapped`.

```nix
{
  inputs.skinnymc.url = "github:jpdagostin0/skinnymc";
  # environment.systemPackages = [ inputs.skinnymc.packages.${pkgs.system}.skinnymc ];
}
```

Build with `nix build .#skinnymc`, or enter a dev shell with `nix develop`.

Wrapper overrides: `additionalLibs`, `additionalPrograms`, `jdks` (put on `SKINNYMC_JAVA_PATHS`),
and on Linux `controllerSupport` and `textToSpeechSupport`.
