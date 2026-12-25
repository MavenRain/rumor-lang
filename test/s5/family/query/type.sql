-- The type hash of base.F becomes that of base.T, which is the hash of its type
-- without the sizes. The text stays.
UPDATE definitions SET type_hash=(SELECT type_hash FROM definitions JOIN names USING(hash) WHERE module='base' AND name='T')
  WHERE hash='79a14c0c85f1aee1128c479574bcd69167b666a60c2fe6ea9bee67f5b8dec28f';
