-- The row of kinds is right. The text of an item that kinds uses does not have its hash.
UPDATE definitions SET text=replace(text,'5','6') WHERE hash=(SELECT hash FROM names WHERE name='kinds_wire');
