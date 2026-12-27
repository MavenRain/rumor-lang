-- The text of kinds_wire has another number. It names the same items, but it does not have its hash.
UPDATE definitions SET text=replace(text,' 5',' 6') WHERE hash=(SELECT hash FROM names WHERE name='kinds_wire');
