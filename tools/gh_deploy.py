# gh_deploy.py: lab.py's own deploy (same files, same sha256 check) for WoLongVR, but with the files taken from this
# worktree (C:\VRLab\games\WoLongVR_ghost) instead of the main tree. The worktree keeps no lab.json on disk, so lab.py
# never mistakes it for a second game.
import sys, os
sys.path.insert(0, r'C:\VRLab\tools')
import lab
c = lab.load('WoLongVR')
c['dir'] = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..'))
lab.deploy(c)
