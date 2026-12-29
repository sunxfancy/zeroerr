Contributing
===========
We encourage developers to contribute to this project, but please follow the rules below:
1. Please ask in the issue before planning to modify whether it is feasible and can be merged into the main branch
2. Please make sure that all unit tests are passed before fixing bugs, and add the unit tests of bugs to the test directory
3. Send all ordinary PRs to `dev`. Only a release promotion from this repository’s `dev` branch may target `master`. See [CI and releases](docs/releasing.en.md).
4. Please be sure to keep the Chinese and English versions consistent when modifying all documents and tutorials. Tutorial filenames and section order are listed in the [documentation index](docs/README.md).
5. Please make sure to use English for comments in the code to avoid compiler encoding problems
6. Make sure that the modified project has been completely built once, so that the merged version `zeroerr.hpp` file in the root directory is consistent with the source code
7. We welcome the extension of special environment use and the integration of third-party libraries. Please put these extensions in the extension directory


## Tips

### Enable the pre-commit hook
This hook script can help auto build and test the project before you submit a commit:
```bash
git config --local core.hooksPath .githooks/
```


