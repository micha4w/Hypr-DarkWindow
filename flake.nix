{
  inputs = {
    hyprland.url = "github:hyprwm/Hyprland";

    nix-filter.url = "github:numtide/nix-filter";
  };

  outputs =
    {
      self,
      hyprland,
      nix-filter,
      ...
    }:
    let
      inherit (hyprland.inputs) nixpkgs;
      forHyprlandSystems =
        fn:
        nixpkgs.lib.genAttrs (builtins.attrNames hyprland.packages) (
          system: fn system nixpkgs.legacyPackages.${system}
        );
    in
    {
      packages = forHyprlandSystems (
        system: pkgs:
        let
          hyprlandPackage = hyprland.packages.${system}.hyprland;
          # hyprlandPackage =
          #   (hyprland.packages.${system}.hyprland.override {
          #     debug = true;
          #     withTests = false;
          #   }).overrideAttrs (old: {
          #     postPatch = (old.postPatch or "") + ''
          #       substituteInPlace CMakeLists.txt --replace-fail 'set(BUILD_TESTING ON)' 'set(BUILD_TESTING OFF)'
          #     '';
          #   });
        in
        rec {
          Hypr-DarkWindow = hyprlandPackage.stdenv.mkDerivation {
            pname = "Hypr-DarkWindow";
            version = "5.5.0";
            src = nix-filter.lib {
              root = ./.;
              include = [
                "src"
                ./Makefile
              ];
            };

            enableParallelBuilding = true;

            nativeBuildInputs = with pkgs; [ pkg-config ];
            buildInputs = [ hyprlandPackage.dev ] ++ hyprlandPackage.buildInputs;

            installPhase = ''
              mkdir -p $out/lib
              install ./out/hypr-darkwindow.so $out/lib/libHypr-DarkWindow.so
            '';

            meta = with pkgs.lib; {
              homepage = "https://github.com/micha4w/Hypr-DarkWindow";
              description = "Apply custom shaders to any Window!";
              license = licenses.mit;
              platforms = platforms.linux;
            };
          };

          default = Hypr-DarkWindow;
        }
      );

      devShells = forHyprlandSystems (
        system: pkgs: {
          default = pkgs.mkShell {
            name = "Hypr-DarkWindow";
            hardeningDisable = [ "fortify" ];

            nativeBuildInputs = with pkgs; [
              clang-tools
              jq
              # chromium
              # waybar
            ];

            inputsFrom = [ self.packages.${system}.Hypr-DarkWindow ];
          };
        }
      );
    };
}
