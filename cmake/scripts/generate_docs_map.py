"""""""""""""""""""""""""""""""""""""""""""""""""""""""""""""""

 ██╗  ██╗ █████╗ ██████╗ ████████╗ █████╗ ███╗   ██╗██╗ █████╗
 ╚██╗██╔╝██╔══██╗██╔══██╗╚══██╔══╝██╔══██╗████╗  ██║██║██╔══██╗
  ╚███╔╝ ███████║██████╔╝   ██║   ███████║██╔██╗ ██║██║███████║
  ██╔██╗ ██╔══██║██╔══██╗   ██║   ██╔══██║██║╚██╗██║██║██╔══██║
 ██╔╝ ██╗██║  ██║██║  ██║   ██║   ██║  ██║██║ ╚████║██║██║  ██║
 ╚═╝  ╚═╝╚═╝  ╚═╝╚═╝  ╚═╝   ╚═╝   ╚═╝  ╚═╝╚═╝  ╚═══╝╚═╝╚═╝  ╚═╝

Edition:
##  02/12/2026 by Tsukini

File Name:
##  generate_docs_map.py

File Description:
##  Generate the map of the contextual help (docs-map.json) from the
##  [contexts] table of the documentation site: the screens of the app
##  and their page online ("settings" = "settings", "question" = "page#id")
"""""""""""""""""""""""""""""""""""""""""""""""""""""""""""""""

##### Import #####
from pathlib import Path
from sys import argv, exit, stderr
import json
import tomllib

##### Function #####
def contexts(source: Path) -> dict[str, str]:
    """The [contexts] table of the site config (empty when the file or the table is missing)."""
    if not source.is_file():
        return {}
    table = tomllib.loads(source.read_text(encoding="utf-8")).get("contexts", {})
    return {str(screen): str(page) for screen, page in table.items() if isinstance(page, str)}

##### Main #####
def main() -> int:
    if len(argv) != 3:
        stderr.write("usage: generate_docs_map.py <site.toml> <docs-map.json>\n")
        return 84
    target = Path(argv[2])
    content = json.dumps(contexts(Path(argv[1])), indent=1, sort_keys=True) + "\n"
    target.parent.mkdir(parents=True, exist_ok=True)
    if not target.is_file() or target.read_text(encoding="utf-8") != content:
        target.write_text(content, encoding="utf-8")
    return 0

if __name__ == "__main__":
    exit(main())
