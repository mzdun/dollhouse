# Changelog

All notable changes to this project will be documented in this file. See [Conventional Commits](https://www.conventionalcommits.org/en/v1.0.0/) and [COMMITS.md](COMMITS.md) for commit guidelines.

## [0.5.0](https://github.com/mzdun/dollhouse/compare/v0.4.0...v0.5.0) (2026-11-29)

### New Features

- add a stationary sun ([92403ee](https://github.com/mzdun/dollhouse/commit/92403ee936219e457854b03bb9474966272513c9))
- add initial shaders, compiled into resulting binaries ([f612ac3](https://github.com/mzdun/dollhouse/commit/f612ac3e8bab543cdfd7921813d643aa6b54bb34))
- textured materials ([71ef9ec](https://github.com/mzdun/dollhouse/commit/71ef9eca833ff3bef0d76981e417dff371856cb7))
- emissive materials ([a99d7b3](https://github.com/mzdun/dollhouse/commit/a99d7b302098b0735123f919695b146aa4205d77))
- export the groups glowing with a light ([82d26bc](https://github.com/mzdun/dollhouse/commit/82d26bca2464bf6c2874906e7202ccf7e3987aac))
- import the groups glowing with a light ([9785113](https://github.com/mzdun/dollhouse/commit/97851133df411c1316d375f8cea5199768613772))
- let each node dim the emissive of its meshes ([d3612c7](https://github.com/mzdun/dollhouse/commit/d3612c78f854620977635738b1073abf3870d575))
- normal maps ([a756bfa](https://github.com/mzdun/dollhouse/commit/a756bfad2732f594e0f2c7555e079bdc009ac424))
- tell AltGr from Alt ([fccfad6](https://github.com/mzdun/dollhouse/commit/fccfad6dd219c92b57d3fb85252498bd8d1b0464))
- **engine**: add the application loop, backend interfaces and camera ([bff93be](https://github.com/mzdun/dollhouse/commit/bff93be0093f31311f9136ea2b40b9323ef9e7a3))
- **engine**: keep drawing while the window is resized ([bfd9d0d](https://github.com/mzdun/dollhouse/commit/bfd9d0d83b318d7f257432e2f2ce46decd666d5c))
- **engine**: describe the scene draws and the lighting ([7384cdd](https://github.com/mzdun/dollhouse/commit/7384cdd56eee82c1e050214ce49e43d3096a4eba))
- **engine**: add input events and bindings ([05cf318](https://github.com/mzdun/dollhouse/commit/05cf318821a6845bd0c83fbafbf1034290c55e7a))
- **engine**: add an orbiting camera ([c5bcf5b](https://github.com/mzdun/dollhouse/commit/c5bcf5bf4ee7e488d0d05c50b7b37dfcef41c2d3))
- **engine**: aim the sun by yaw and pitch ([cf898ac](https://github.com/mzdun/dollhouse/commit/cf898acaf869727d84a4e7b9d3cc85bf01660947))
- **inspector**: add the Inspector app ([03ebbe9](https://github.com/mzdun/dollhouse/commit/03ebbe99dbe787b91316c23faec1c1287e48f93e))
- **inspector**: load the model on a loader thread ([70f2472](https://github.com/mzdun/dollhouse/commit/70f24724ed3af81793904a2b8bbe8013d97d43ad))
- **inspector**: draw the model ([2886820](https://github.com/mzdun/dollhouse/commit/2886820f66cf8af457611b37f6ca29e87f57c406))
- **inspector**: reload the model when its files change ([2e48f0a](https://github.com/mzdun/dollhouse/commit/2e48f0a9da5b470016155858f436b1562e25d5f1))
- **inspector**: orbit the model with the mouse, the keyboard and a gamepad ([046d743](https://github.com/mzdun/dollhouse/commit/046d743d9464b123837041015db1d3be04289dad))
- **inspector**: center the camera on the model ([0903051](https://github.com/mzdun/dollhouse/commit/0903051be34e741fd692abcbc6afd80220b24a1d))
- **inspector**: add a panel for the sun ([aa803af](https://github.com/mzdun/dollhouse/commit/aa803af654d4ff6893a74c3d328b5faebb1b508d))
- **inspector**: add an exposure slider to the sun panel ([a865910](https://github.com/mzdun/dollhouse/commit/a8659104db34f006ba5648c43dbc6df1fa006c98))
- **inspector**: pick the tone map in the sun panel ([d7360a4](https://github.com/mzdun/dollhouse/commit/d7360a4c7804f832eb492485317a818d7c0aeddc))
- **inspector**: control the lights in a Controls panel ([353d071](https://github.com/mzdun/dollhouse/commit/353d0719af80458b8e0c7519e4dba1dbaa52b0e0))
- **io**: write a copy of a model in a pose ([c2740ae](https://github.com/mzdun/dollhouse/commit/c2740ae58eac983dd3233585203102a430e56940))
- **io**: give the imported model a title ([93c119d](https://github.com/mzdun/dollhouse/commit/93c119d02ffc8489f2fa6386e8e7a39a2ce745d0))
- **io**: list the files a model is read from ([d3041a8](https://github.com/mzdun/dollhouse/commit/d3041a89bf4bf09f363412a5ed1e60daf78293bf))
- **io**: turn the shininess of other formats into roughness ([77dedcc](https://github.com/mzdun/dollhouse/commit/77dedccb8e33c849e020d8c5e3f5cd59442183a2))
- **models**: compute the moves of nodes from the states of active objects ([51d0b00](https://github.com/mzdun/dollhouse/commit/51d0b00296f4ff4018367229689ff2bb6b1135d0))
- **models**: emissive paints ([52ebfc7](https://github.com/mzdun/dollhouse/commit/52ebfc71ddd567922c90f41e7c6b7fadc5ee8a8d))
- **sdl3**: replace the GLFW placeholder with the SDL3 platform and window ([e7f7338](https://github.com/mzdun/dollhouse/commit/e7f7338e7a14a7d8d677121f9d9cc82fd65c6bc5))
- **sdl3**: add the SDL GPU device, renderer and ImGui pass ([7bd75ce](https://github.com/mzdun/dollhouse/commit/7bd75cef5a986d1f8b199bb3e5ccd26bb60ee132))
- **sdl3**: add the ImGui GPU stack ([756e527](https://github.com/mzdun/dollhouse/commit/756e527855f096722bebe62db0bcaf0e5131c222))
- **sdl3**: translate keyboard, mouse and gamepad events ([bfb77cc](https://github.com/mzdun/dollhouse/commit/bfb77cc04b35c55f1a03c1930af36f7205ad3bbc))
- **sdl3-gpu**: add a depth buffer and group the passes by it ([e26c63b](https://github.com/mzdun/dollhouse/commit/e26c63b60d7f7aa02fc6bb220d8a97e99c0265e2))
- **sdl3-gpu**: draw the model in a scene pass ([af361be](https://github.com/mzdun/dollhouse/commit/af361bee71bf27452b5ea73d5c7c8bc745e8de81))
- **sdl3-gpu**: draw semi-transparent materials ([a56346a](https://github.com/mzdun/dollhouse/commit/a56346a741185824b2f8561a7841f38047180696))
- **sdl3-gpu**: shade with the metallic and roughness of the materials ([d137aeb](https://github.com/mzdun/dollhouse/commit/d137aeb37b3f0c0df0d0b3d6ee9ab0b843f7260b))
- **sdl3-gpu**: tone map the scene ([c3aa2db](https://github.com/mzdun/dollhouse/commit/c3aa2dbfb6ebf753edeb260091d3e7676bccb20d))
- **ui**: add pyxel-ui owning the ImGui context ([1dcc8c9](https://github.com/mzdun/dollhouse/commit/1dcc8c98192c2e10fc65ad31e57500352ffd8f6a))
- **ui**: tell the loop when ImGui wants the mouse or the keyboard ([e22a712](https://github.com/mzdun/dollhouse/commit/e22a712648f73baf560392262922078022f03304))
- **ui**: feed ImGui from the engine events ([fac7311](https://github.com/mzdun/dollhouse/commit/fac7311429e58959c9fe1cbd05ee9509f82e8efe))
- **ui**: draw with the UI font of the OS ([1b2ae33](https://github.com/mzdun/dollhouse/commit/1b2ae339bd06202df318d0907c1ec0cf7c33ffb2))
- **verify**: emulate the actions of active objects ([be00dbd](https://github.com/mzdun/dollhouse/commit/be00dbdee6d91f69ee870685e1f05e0b564adab5))

### Bug Fixes

- run helper script on ctest backed by VS proj ([c854ca2](https://github.com/mzdun/dollhouse/commit/c854ca2500e84fcd21fd4e72f3d7d318effcaa54))
- turn support for @answer files ([fd76470](https://github.com/mzdun/dollhouse/commit/fd76470a74d51c4588b8b03274508976b2244169))
- **inspector**: show the help and the errors without a console ([4973c24](https://github.com/mzdun/dollhouse/commit/4973c249951d20b4eb23d75b80b93575dc610ab0))
- **io**: use the alpha of glTF materials only in the BLEND mode ([d575064](https://github.com/mzdun/dollhouse/commit/d575064b1389de31e4dc5357b8409c57ebef23ae))
- **models**: value-initialize the amount of axis interactions ([9770d89](https://github.com/mzdun/dollhouse/commit/9770d89d20c31d7f59473d2b525f338e6ab607b7))

### Documentation

- add a security policy ([3f5e758](https://github.com/mzdun/dollhouse/commit/3f5e758480f8822ab989852c2abeefd3ea09e057))
- use a tagged address for conduct reports ([839ffef](https://github.com/mzdun/dollhouse/commit/839ffef8b25c521f67885a610a2fb9a0d136bb46))
- let instant state changes reach the wires ([189b5e5](https://github.com/mzdun/dollhouse/commit/189b5e5afa8fa8f13dfba6e2e6e94834c76c3393))
- plan the UI framework on SDL3 with GPU API ([19455e1](https://github.com/mzdun/dollhouse/commit/19455e1ad48bfd0bba67147ab4ce0e170da590d7))
- plan optional apps and tools under extras ([6a05a2c](https://github.com/mzdun/dollhouse/commit/6a05a2c453efb70ee9b93e165d383eb4e5dfbe7e))
- plan the loader and watcher threads ([ab5711e](https://github.com/mzdun/dollhouse/commit/ab5711e28077202c56db59de51a47d9f4e8dad31))
- describe the cameras and their input bindings ([e0c3323](https://github.com/mzdun/dollhouse/commit/e0c33230f20b7196da23fdf0e87875d83a574c70))
- add material milestones to the roadmap ([b7503c1](https://github.com/mzdun/dollhouse/commit/b7503c1780d61a9dc58c117af5523e5c8f29e48b))
- add a tone map to the roadmap ([8f26383](https://github.com/mzdun/dollhouse/commit/8f26383046f9d524fb21e8c4fba79dd571dae865))
- add a floating-point color target to the roadmap ([b700eb9](https://github.com/mzdun/dollhouse/commit/b700eb9a97ed7c7802c54cf6bb4ca3a2cfec8147))
- tick the finished Inspector items ([24a2bd9](https://github.com/mzdun/dollhouse/commit/24a2bd990654774de450e597f7682b1dc9207a57))
- add advanced glTF import to the roadmap ([02e2575](https://github.com/mzdun/dollhouse/commit/02e2575fe7eec116d6301e9b8e0d2f0f3e573769))
- let a light name the groups glowing with it ([82fa0fa](https://github.com/mzdun/dollhouse/commit/82fa0fa05ad10c506a8b04db0dd97e05bfd8a3eb))

## [0.4.0](https://github.com/mzdun/dollhouse/compare/v0.3.0...v0.4.0) (2026-11-24)

### New Features

- **interactions**: load active objects for running them ([61d6d85](https://github.com/mzdun/dollhouse/commit/61d6d85f566302e231c7087c21df6bb3b65273d3))
- **interactions**: check the rules on import ([6b3982a](https://github.com/mzdun/dollhouse/commit/6b3982aafe52ca93c0fb36cf41d3f08d8e7cfb95))
- **interactions**: check the rules before exporting ([df9b587](https://github.com/mzdun/dollhouse/commit/df9b5871bcd463dee9f070a731d0b74d5a347e11))
- **interactions**: read active objects from glTF 2 files ([98bc0cc](https://github.com/mzdun/dollhouse/commit/98bc0ccc89a5b3d8ef54e7643151b64c0411ffa2))
- **interactions**: write active objects to glTF 2 files ([d185f83](https://github.com/mzdun/dollhouse/commit/d185f83f815bb9cd0fb908df2f570753052bea85))
- **interactions**: pass active objects through the sink ([4d2af2b](https://github.com/mzdun/dollhouse/commit/4d2af2b0f477189cb693b73b286c751ce96920b0))
- **interactions**: let groups declare active objects ([111528e](https://github.com/mzdun/dollhouse/commit/111528e9659a8543616b47f1e6dba072ec2e8ecf))
- **interactions**: add the C++ declarations of active objects ([9e63afa](https://github.com/mzdun/dollhouse/commit/9e63afa1e2935a37c50e671ef1c2b3c6052663f8))
- **io**: import models into a loaded model ([2ed2a4d](https://github.com/mzdun/dollhouse/commit/2ed2a4d178ba3e712280913d92e2fe5cadc11e02))
- **shapes**: declare active objects from Python ([51fd94c](https://github.com/mzdun/dollhouse/commit/51fd94cb99695de3d53eb2199dfe63658e77e6f4))
- **verify**: add a tool verifying model files ([ac3e7db](https://github.com/mzdun/dollhouse/commit/ac3e7dbd14753ca189f8a0d66b55d74e5dabe343))

### Bug Fixes

- remove compilation issue on GCC ([55a574c](https://github.com/mzdun/dollhouse/commit/55a574c3bb5e9007560724e9aa4ad8cf50743f66))
- **docs**: define the order of declaration on export ([d6c3db4](https://github.com/mzdun/dollhouse/commit/d6c3db44aa06fa20c5e4b1a8f795b60f9a11a349))
- **interactions**: leave out targets with no changes left ([3b3f8f9](https://github.com/mzdun/dollhouse/commit/3b3f8f915e2840041d554a4ec23291ef0027761f))
- **interactions**: remember an imported scene only once it is complete ([2c39d30](https://github.com/mzdun/dollhouse/commit/2c39d301d804292f8747cfe5c2075e407e854f14))
- **interactions**: refuse actions with an empty label ([385ef48](https://github.com/mzdun/dollhouse/commit/385ef48b2390e85b0a199a26f3a7f1ed30b0570e))
- **interactions**: generate light names without a dot ([33dc4b5](https://github.com/mzdun/dollhouse/commit/33dc4b5bbe8c8f753d4e7756555a6584939e5cfc))
- **interactions**: tell imported scenes apart by more than the address ([0613c8d](https://github.com/mzdun/dollhouse/commit/0613c8d12c8593d271fb6fd14241adbceb9851c8))
- **interactions**: keep light names on export ([7444025](https://github.com/mzdun/dollhouse/commit/74440252d7831e07ee9aca64769872c07744cefb))

## [0.3.0](https://github.com/mzdun/dollhouse/compare/v0.2.1...v0.3.0) (2026-11-24)

### New Features

- read `PYXEL_lights_area` lights back ([66683de](https://github.com/mzdun/dollhouse/commit/66683def69e53801225057c01c546308fd6b5b2a))
- add lights export to glTF 2 JSON files ([99b7ae0](https://github.com/mzdun/dollhouse/commit/99b7ae094cd49cdcc69dec880be290a84e945c77))

### Bug Fixes

- **docs**: note down an edge case discovered by reviewer ([bc7783f](https://github.com/mzdun/dollhouse/commit/bc7783f866c2cc13a4c2f56997c3e6ac49c9879f))
- **docs**: mark the interactions spec done in the roadmap ([c60706c](https://github.com/mzdun/dollhouse/commit/c60706cf144450c9383211548979201e19fdb589))
- **docs**: make the plans schema follow the interactions spec ([f3f2659](https://github.com/mzdun/dollhouse/commit/f3f26592d8ab8260c7ce4ce2ba9dd46ff1b48b19))
- **docs**: describe the model interactions extension ([2816b8a](https://github.com/mzdun/dollhouse/commit/2816b8a588a51a69788e32cdf040302ecfb7d2c9))

## [0.2.1](https://github.com/mzdun/dollhouse/compare/v0.2.0...v0.2.1) (2026-11-24)

### Bug Fixes

- guard the paints during export ([d439e5a](https://github.com/mzdun/dollhouse/commit/d439e5ad0a090f2979b71663dbc1760365999d8b))
- refuse configuration changes while building ([f58517a](https://github.com/mzdun/dollhouse/commit/f58517aedb524ea937a873495b28e21f7c3a728a))
- let models be added and built from many threads ([df66126](https://github.com/mzdun/dollhouse/commit/df6612620dca3f1fd2d969c9dbb1f3045a0688ec))

## [0.2.0](https://github.com/mzdun/dollhouse/compare/v0.1.0...v0.2.0) (2026-11-20)

### New Features

- add str helpers, use UTF-8 for all paths ([8ff20fe](https://github.com/mzdun/dollhouse/commit/8ff20fe6759477b014bef8d51ac7dbed3d926130))
- export glb2 PYXEL_lights_area ([a2a4765](https://github.com/mzdun/dollhouse/commit/a2a4765396b5bb892d35ed1d995e58013cb1e587))
- export lights to glb2 ([646dc53](https://github.com/mzdun/dollhouse/commit/646dc538957b62389dc0163f0c120a0cde7967c7))
- **cli**: list exported models as YAML ([bb8b54b](https://github.com/mzdun/dollhouse/commit/bb8b54b58a8e7b7de9bbbbbc4cb0aeabd310a3af))

### Bug Fixes

- stop declaring the shapes module safe without the GIL ([d54d8d0](https://github.com/mzdun/dollhouse/commit/d54d8d04ba3abe989b5a412ff24841c1ad6ef4c5))
- let only the output call, which entered a scope, exit it ([099cd7b](https://github.com/mzdun/dollhouse/commit/099cd7ba445fecec9dafd4a05cff59e9d183bcc3))
- refuse models registered while Python shuts down ([aeef73b](https://github.com/mzdun/dollhouse/commit/aeef73bdfb82587b934834d4762909309a5375b0))
- reject NaN and infinity in models ([352efc8](https://github.com/mzdun/dollhouse/commit/352efc87cdc8bde8c251ab44ba771193cbd5274d))
- stop CSG stack overflow on dense solids ([a7bd294](https://github.com/mzdun/dollhouse/commit/a7bd2942a1fa7d0212fc38ac4ecb606ffec2c55c))
- do not allow the model files to escape the output directory ([4639aa2](https://github.com/mzdun/dollhouse/commit/4639aa2a0d433fd222f313a7b96000206de214c7))
- **cli**: load scripts from their files ([2dfbe6d](https://github.com/mzdun/dollhouse/commit/2dfbe6dfa1690f81f1fee8aae282d92d68fd9a3f))
- **docs**: split the roadmap into runnable stages ([6074f2e](https://github.com/mzdun/dollhouse/commit/6074f2ec4829ac98bada87cab85d30d4a40ad052))
- **docs**: describe the version 1 project format ([5fd92d3](https://github.com/mzdun/dollhouse/commit/5fd92d316265251da741964dbf5eee2aef21527f))

## [0.1.0](https://github.com/mzdun/dollhouse/compare/v0.0.0...v0.1.0) (2026-11-16)

### New Features

- initial light export ([35e6712](https://github.com/mzdun/dollhouse/commit/35e671279619dd6b44939f6c80c9f2e0d97bf2a5))
- add light to a group in a model ([9907709](https://github.com/mzdun/dollhouse/commit/9907709ad23af9720e697cfbc425986ec19ea510))
- keep transformations of named groups in exported nodes ([5f20272](https://github.com/mzdun/dollhouse/commit/5f20272103a8ff48b95445187ff05ab11b39f575))
- add light definition ([96934ed](https://github.com/mzdun/dollhouse/commit/96934edcb5595665f1cb8a28de48c69a7c8cfa17))
- run a set of scripts through python -m shapes ([d193f67](https://github.com/mzdun/dollhouse/commit/d193f674334fed57b550160cf22da1a8dc946e37))
- export models with diffusion materials ([979390f](https://github.com/mzdun/dollhouse/commit/979390f325bb77112ea84c1d6754e039c4124957))
- provide python bindings ([33db609](https://github.com/mzdun/dollhouse/commit/33db609d4715b138460cd685155524f867a65770))
- pyxel-model hierarchy and diffusion materials ([6f5faf2](https://github.com/mzdun/dollhouse/commit/6f5faf268d1c7f55a837e699afb9b77d7d0c2e1a))

### Bug Fixes

- stabilize tests by modifying compiler params ([e2ab18b](https://github.com/mzdun/dollhouse/commit/e2ab18b0cae3a232b12d89e1d7aa8ad90ea2141d))
