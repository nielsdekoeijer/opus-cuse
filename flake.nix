{
  description = "Stream Ogg Opus as PCM through a CUSE device";
  inputs.nixpkgs.url = "github:nixos/nixpkgs?ref=nixos-unstable";

  outputs = { nixpkgs, ... }:
    let
      forLinux = nixpkgs.lib.genAttrs [ "x86_64-linux" "aarch64-linux" ];
    in {
      packages = forLinux (system:
        let pkgs = nixpkgs.legacyPackages.${system};
        in {
          default = pkgs.stdenv.mkDerivation {
            pname = "opus-cuse";
            version = "0.1.0";
            src = pkgs.lib.fileset.toSource {
              root = ./.;
              fileset = pkgs.lib.fileset.unions [ ./Makefile ./src ];
            };
            nativeBuildInputs = [ pkgs.pkg-config ];
            buildInputs = [ pkgs.fuse3 pkgs.opusfile pkgs.libopus pkgs.libogg ];
            installPhase = ''
              install -Dm755 opus-cuse "$out/bin/opus-cuse"
            '';
          };
        });

      devShells = forLinux (system:
        let pkgs = nixpkgs.legacyPackages.${system};
        in {
          default = pkgs.mkShell {
            nativeBuildInputs = [ pkgs.pkg-config pkgs.clang-tools pkgs.bear ];
            buildInputs = [ pkgs.fuse3 pkgs.opusfile pkgs.libopus pkgs.libogg ];
          };
        });
    };
}
