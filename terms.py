"""Local, extractive term index. No additional model calls or manuscript uploads."""
from collections import Counter, defaultdict
from math import log1p, sqrt
import re

STOP = set("""that these those their there they them then than this with which where when while what
your from about more just being have would should could into only does also been other through
doesn between without each think because much some like will after before even very would still
something nothing rather might make most every really here means such same different many first
itself simply never always understand another further example know longer continue want someone
things some both over under else know own life next whether question answer perhaps questions
said saying looking look world take language humans people tell human point part often becomes
isn don doesn why how one two who you our can but any its for are has not and was may had now
get did way out new him her his all she too see ask say yes let yet use our any how more actually
right possible sounds imagine going sense another thing such once much appear already seems
help exactly less particular kind come enough person sometimes little well become certain doing
when because happens something anything everything william prism chatgpt conversation conversations
reader author text chapter interview assistant response dialogue please thanks thank again seen plainly exists fail partly keep must comes requires remains
frozen embedded stripped forms require changes turn behind includes affects threatens helps reduces
gets making becoming going somewhere made doing take says sense mean risks confusing neither
therefore further happen continue anything later makes taken differently tries among almost given
around happens specific asking remain enough away want needs leads depends understood give takes""".split())


def words(text):
    return [w.casefold() for w in re.findall(r"[^\W\d_]+", text)]


def useful(w):
    return len(w) >= 4 and w not in STOP


def index_terms(parts, graph):
    # Overlapping passage windows repeat 350 characters at each join.
    passages=[]
    for label, text in parts.items():
        if label.rsplit(".",1)[-1]!="1":
            text=text[350:]
        for sentence in re.split(r"(?<=[.!?])\s+",text):
            if len(sentence)>=20:
                passages.append((label,sentence))
    tokens=[words(s) for _,s in passages]
    vocab=[set(w for w in row if useful(w)) for row in tokens]
    df=Counter(w for row in vocab for w in row)
    occurrences=defaultdict(list)
    for i,row in enumerate(tokens):
        for j,w in enumerate(row):
            if not useful(w):
                continue
            occurrences[w].append(i)
            if j and useful(row[j-1]) and row[j-1]!=w:
                pair=row[j-1]+" "+w
                if len(pair)<=25 and pair in passages[i][1].casefold():
                    occurrences[pair].append(i)
    fields=graph["axes"]+graph["views"]
    scores={}
    for field in fields:
        description=" ".join([field["name"], field["quote"],field.get("meaning",""),
                              field.get("reading",""),field.get("related",""),
                              *field.get("subjects",[]),*(x["why"] for x in field.get("links",[]))])
        keywords={w for w in words(description) if useful(w)}
        weights={w:1/sqrt(1+df[w]) for w in keywords}
        scores[field["name"]]=[
            sum(weights[w] for w in row & keywords)/sqrt(max(1,len(row)))
            + (1 if field["quote"] and field["quote"] in passages[i][1] else 0)
            for i,row in enumerate(vocab)]
    candidates={}
    for term,ids in occurrences.items():
        if len(ids)<(2 if " " in term else 3) and len(tokens)>50:
            continue
        if len(term)>25 or any(term==f["name"].casefold() for f in fields):
            continue
        affinities={}
        for name,values in scores.items():
            best=sorted((values[i] for i in set(ids)), reverse=True)[:6]
            affinities[name]=sum(best)/sqrt(len(best))
        candidates[term]=affinities
    chosen={}
    ranked={}
    for field in fields:
        name=field["name"]
        def rank(t):
            a=candidates[t]
            specific=a[name]/(.05+sum(a.values())/len(a))
            return a[name]*sqrt(specific)*log1p(len(occurrences[t]))*(1.7 if " " in t else 1)
        order=sorted(candidates,key=rank,reverse=True)
        if not order or rank(order[0])<=0:
            continue
        ranked[name]={t:round(rank(t)/rank(order[0]),4) for t in order}
        picked=set()
        for t in order:
            if rank(t)<=0 or picked.intersection(t.split()):
                continue
            chosen.setdefault(t,{})
            picked.update(t.split())
            if len(picked)>=7:
                break
    for t in chosen:
        chosen[t]={name:scores[t] for name,scores in ranked.items()}
    result=[]
    for term in chosen:
        weights=chosen[term]
        ids=occurrences[term]
        best=max(ids,key=lambda i:sum(scores[name][i]*weight for name,weight in weights.items()))
        label,quote=passages[best]
        pos=quote.casefold().find(term)
        if pos<0:
            continue
        start=max(0,pos-84)
        # Shared sentences distinguish a word's local context from its global frequency.
        observed=set(ids)
        related={}
        for other in chosen:
            if other==term or term in other or other in term:
                continue
            shared=len(observed.intersection(occurrences[other]))
            if shared:
                related[other]=round(shared/sqrt(len(observed)*len(set(occurrences[other]))),4)
        links=sorted(related,key=related.get,reverse=True)[:8]
        result.append(dict(term=term,count=len(ids),passage=label,near={t:related[t] for t in links},
                           quote=quote[start:start+190],weights=weights))
    return result
