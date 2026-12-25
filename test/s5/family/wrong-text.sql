-- One byte of the text of stored.F. The hashes stay.
UPDATE definitions SET text=replace(text,'grid 0','grid 1')
  WHERE hash='463252c6511b67627c8b4d7b1827e1c111e9e5d77fe434a9bd2047ae7ce2f364';
