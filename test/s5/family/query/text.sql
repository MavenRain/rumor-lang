-- The body of base.F changes. The hashes stay.
UPDATE definitions SET text=replace(text,'Fin _v0','Fin 2')
  WHERE hash='79a14c0c85f1aee1128c479574bcd69167b666a60c2fe6ea9bee67f5b8dec28f';
