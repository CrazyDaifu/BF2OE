"""Run the current .apply transaction against isolated files with injected failures."""
import argparse
from pathlib import Path

from test_host_row_policy import run_fixture

if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--stock-exe', type=Path, help='Include original-restore cases using a copy of the exact BF2 1.5 image.')
    run_fixture(transaction=True, stock_exe=parser.parse_args().stock_exe)
