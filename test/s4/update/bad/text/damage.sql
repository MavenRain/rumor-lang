UPDATE definitions SET text=replace(text,':= #',':= (fun (_v0 : Bool) => _v0) #') WHERE hash=(SELECT hash FROM names WHERE name='c');
