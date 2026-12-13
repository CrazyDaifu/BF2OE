"""Source guard for strict ordinary snapshots. Windows cases live in VerifyFilePublishTimes.cs."""
from pathlib import Path
import unittest
R=Path(__file__).resolve().parents[1];S=R/'work/bf2-native/Host/Storage'
class PublishTimeContracts(unittest.TestCase):
 def test_global_snapshot_stays_strict(self):
  s=(S/'WindowsFileOps.cs').read_text(encoding='utf-8-sig')
  same=s.split('internal bool Same(FileSnapshot other,bool identity){',1)[1].split('\n        }',1)[0]
  for field in ['Identity.Same','SHA256==other.SHA256','CreationFileTime==other.CreationFileTime','WriteFileTime==other.WriteFileTime','AclSHA256==other.AclSHA256']:
   self.assertIn(field,same)
if __name__=='__main__':unittest.main()
