{
  description = "revise: a small, fast, embeddable C/C++ compiler";
  inputs.nixpkgs.url = "github:NixOS/nixpkgs/nixpkgs-unstable";
  inputs.systems.url = "github:nix-systems/default";
  inputs.flake-utils = {
    url = "github:numtide/flake-utils";
    inputs.systems.follows = "systems";
  };

  outputs =
    { nixpkgs, flake-utils, ... }:
    flake-utils.lib.eachDefaultSystem (
      system:
      let
        pkgs = nixpkgs.legacyPackages.${system};
        inherit (pkgs) lib stdenv;
        onLinux = lib.optionals stdenv.hostPlatform.isLinux;
        onX64Linux = lib.optionals (system == "x86_64-linux");
        arm = pkgs.pkgsCross.aarch64-multiplatform;
        win = pkgs.pkgsCross.mingw-msvcrt-x86_64;
      in
      {
        # The compiler itself, finding the C library in the Nix store.
        packages.default = stdenv.mkDerivation {
          pname = "rcc";
          version = "0.1.0";
          src = lib.fileset.toSource {
            root = ./.;
            fileset = lib.fileset.unions [ ./src ./tools ];
          };
          buildPhase = ''
            runHook preBuild
            $CC -std=c99 -O2 src/rcc.c -o rcc ${
              lib.optionalString stdenv.hostPlatform.isLinux ''
                '-DRCC_DEFAULT_INCLUDE="${lib.getDev stdenv.cc.libc}/include"' \
                '-DRCC_DEFAULT_LIBRARY="${lib.getLib stdenv.cc.libc}/lib"' \
                '-DRCC_DEFAULT_LINKER="${stdenv.cc.bintools.dynamicLinker}"'
              ''
            }
            $CC tools/amalgamate.c -o amalgamate && ./amalgamate rcc.h src
            runHook postBuild
          '';
          installPhase = ''
            runHook preInstall
            install -Dm755 rcc $out/bin/rcc
            install -Dm644 rcc.h $out/include/rcc.h
            runHook postInstall
          '';
          meta.mainProgram = "rcc";
        };
        devShells.default = pkgs.mkShell (
          {
            packages = [
              pkgs.gnumake
              # clang without its wrapper hooks, so that `cc` stays gcc
              (pkgs.writeShellScriptBin "clang" ''exec ${pkgs.clang}/bin/clang "$@"'')
            ]
            ++ onLinux [
              pkgs.tinycc
              pkgs.gdb
              pkgs.csmith
              pkgs.qemu-user
              pkgs.llvm
              pkgs.lld
            ]
            ++ onX64Linux [
              pkgs.wine64
              win.buildPackages.gcc
              arm.buildPackages.gcc
            ];
            hardeningDisable = [ "all" ];
          }
          // lib.optionalAttrs stdenv.hostPlatform.isLinux {
            # Where rcc finds the C library, since NixOS has no /usr/include.
            RCC_INCLUDE_PATH = "${lib.getDev stdenv.cc.libc}/include";
            RCC_LIBRARY_PATH = "${lib.getLib stdenv.cc.libc}/lib";
            RCC_DYNAMIC_LINKER = stdenv.cc.bintools.dynamicLinker;
            RCC_STATIC_LIBC = "${lib.getOutput "static" stdenv.cc.libc}/lib:${stdenv.cc.cc}/lib/gcc/${stdenv.hostPlatform.config}/${stdenv.cc.cc.version}"; # for the test of -static
          }
          // lib.optionalAttrs (system == "x86_64-linux") {
            # The same for the cross targets that the test suite covers.
            RCC_ARM64_LINUX_INCLUDE_PATH = "${lib.getDev arm.stdenv.cc.libc}/include";
            RCC_ARM64_LINUX_LIBRARY_PATH = "${lib.getLib arm.stdenv.cc.libc}/lib:${arm.stdenv.cc.cc}/lib/gcc/${arm.stdenv.hostPlatform.config}/${arm.stdenv.cc.cc.version}";
            RCC_ARM64_LINUX_DYNAMIC_LINKER = "${lib.getLib arm.stdenv.cc.libc}/lib/ld-linux-aarch64.so.1";
            RCC_X64_WINDOWS_INCLUDE_PATH = "${lib.getDev win.stdenv.cc.libc}/include";
            RCC_X64_WINDOWS_LIBRARY_PATH = "${lib.getLib win.stdenv.cc.libc}/lib:${win.stdenv.cc.cc}/lib/gcc/${win.stdenv.hostPlatform.config}/${win.stdenv.cc.cc.version}";
          }
        );
      }
    );
}
