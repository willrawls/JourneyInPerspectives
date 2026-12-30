"""Translate private JIP1 frames and bookmarks into named JSON and back."""
import math
from pathlib import Path

# Keep native order in sync with Moment::fields in journeys.h.
FIELDS = """point observer secondObserver space compare inside sourceOnly page
simulationTime yaw pitch zoom activeAxis eyeX eyeY eyeZ
selected bankStart lastAxis cruise detail hidePanels artOnly
approaching depth goal clock arrival drift generated sketch trails
physical somatic informational subjective""".split()
MARK = """observer secondObserver compare space physical somatic informational subjective
simulationTime yaw pitch zoom eyeX eyeY eyeZ page inside""".split()
FLAGS = set("compare inside sourceOnly cruise detail hidePanels artOnly drift generated sketch trails".split())
SPACES = ("Physical", "Somatic", "Informational", "Subjective")
INTEGER = {"page", "bankStart"}
TABLE = dict(point="nodes", selected="nodes", approaching="nodes", observer="observers",
             secondObserver="observers", activeAxis="dimensions", lastAxis="dimensions")
OPTIONAL = {"approaching","activeAxis","lastAxis"}
HEADER = "nodeCount observerCount dimensionCount libraryId durationMs".split()
LINE = "x y size text font".split()


def require(condition):
    if not condition:
        raise ValueError("Invalid journey, bookmark or report data.")


def number(value):
    require(type(value) in (int,float) and math.isfinite(value))
    return str(value)


class Names:
    def __init__(self, tables):
        self.tables = tables
        self.ids = {}
        for key, names in tables.items():
            require(key in TABLE.values() and isinstance(names,list))
            require(all(isinstance(s,str) and s and "\n" not in s and "\r" not in s for s in names))
            self.ids[key] = {s:i for i,s in enumerate(names)}
            require(len(self.ids[key]) == len(names))

    def decode(self, field, raw):
        if field in TABLE:
            i = int(raw)
            if field in OPTIONAL and i == -1:
                return None
            require(i >= 0)
            return self.tables[TABLE[field]][i]
        if field == "space":
            require(int(raw) in range(len(SPACES)))
            return SPACES[int(raw)]
        if field in FLAGS:
            require(raw in ("0","1"))
            return raw == "1"
        return int(raw) if field in INTEGER else float(raw)

    def encode(self, field, value):
        if field in TABLE:
            if value is None and field in OPTIONAL:
                return "-1"
            return str(self.ids[TABLE[field]][value])
        if field == "space":
            return str(SPACES.index(value))
        if field in FLAGS:
            require(type(value) is bool)
            return str(int(value))
        if field in INTEGER:
            require(type(value) is int)
        return number(value)

    def pivots(self, tokens):
        require(len(tokens)%2==0)
        return {self.decode("activeAxis",k):float(a) for k,a in zip(tokens[::2],tokens[1::2])}

    def angles(self, obj):
        for name,angle in obj.items():
            yield self.encode("activeAxis",name)
            yield number(angle)

    def bookmarks(self, lines):
        require(len(lines)%2==0)
        result = []
        for point,line in zip(lines[::2],lines[1::2]):
            tokens = line.split()
            require(len(tokens)>=15)
            if len(tokens)==15:
                tokens += ["0","0"]
            mark = {f:self.decode(f,t) for f,t in zip(MARK,tokens)}
            rest = tokens[len(MARK):]
            if rest and rest[0]=="-1":
                mark["activeAxis"]=self.decode("activeAxis",rest[1])
                rest=rest[2:]
            result.append(dict(point=point,**mark,pivots=self.pivots(rest)))
        return result

    def restore_marks(self, marks):
        result = []
        for m in marks:
            fields=[self.encode(k,m[k]) for k in MARK]
            if m.get("activeAxis") is not None:
                fields.extend(["-1",self.encode("activeAxis",m["activeAxis"])])
            fields.extend(self.angles(m["pivots"]))
            result.extend([m["point"]," ".join(fields)])
        return result

    def journey(self, path):
        with Path(path).open(encoding="ascii") as f:
            header = f.readline().split()
            require(len(header)==7 and header[0]=="JIP1")
            meta={key:int(raw) for key,raw in zip(HEADER,header[1:])}
            # Preserve 64-bit identifiers even in JavaScript editors.
            meta["libraryId"]=str(meta["libraryId"])
            visits=[]
            prior={}
            for line in f:
                tokens=line.split()
                if not tokens:
                    continue
                require(len(tokens)>=len(FIELDS)+2)
                state={k:self.decode(k,t) for k,t in zip(FIELDS,tokens[1:])}
                tail=tokens[len(FIELDS)+1:]
                require(int(tail[0])*2==len(tail)-1)
                state["pivots"]=self.pivots(tail[1:])
                point=state.pop("point")
                observer=state.pop("observer")
                ms=int(tokens[0])
                if not visits or (point,observer)!=(visits[-1]["point"],visits[-1]["observer"]):
                    visits.append(dict(point=point,observer=observer,startMs=ms,frames=[]))
                    prior={}
                changes={k:v for k,v in state.items() if k not in prior or prior[k]!=v}
                visits[-1]["frames"].append(dict(atMs=ms,**changes))
                prior=state
        require(visits and visits[-1]["point"]==self.decode("point",header[-1]))
        return dict(name=path.name,visits=visits,**meta)

    def restore_journey(self, journey):
        visits=journey["visits"]
        require(visits)
        header=[str(journey[k]) for k in HEADER]
        require(all(v.isascii() and v.isdecimal() and len(v)<=20 for v in header))
        yield "JIP1 "+" ".join(header)+" "+self.encode("point",visits[-1]["point"])+"\n"
        for visit in visits:
            frames=visit["frames"]
            require(frames and visit["startMs"]==frames[0]["atMs"])
            state={}
            for frame in frames:
                require(type(frame["atMs"]) is int and not {"point","observer"}.intersection(frame))
                state.update(frame)
                state.update(point=visit["point"],observer=visit["observer"])
                fields=[self.encode(k,state[k]) for k in FIELDS]
                angles=state["pivots"]
                yield " ".join([str(frame["atMs"]),*fields,str(len(angles)),*self.angles(angles)])+"\n"
