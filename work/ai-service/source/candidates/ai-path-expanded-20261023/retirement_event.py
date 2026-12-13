"""Local payload kind-7 ABI: w1 is status; w10 is caller owner."""
def matches(request,event):
    return (isinstance(event,dict) and event.get('kind')==7
        and event.get('w0')==request.get('resource')
        and event.get('w10')==request.get('owner')
        and isinstance(event.get('sequence_extended'),int)
        and event['sequence_extended']>request.get('request_id',event['sequence_extended']))

class GenerationChanged(ValueError):
    """Pre-publication identity mismatch; never authorizes publishing or reuse."""
    def __init__(self,expected=None,observed=None,message='request generation changed before publication'):
        super().__init__(message)
        self.expected=expected;self.observed=observed

def classify_native_pack_error(message):
    # Exact existing native pack ABI diagnostic, not arbitrary ValueError text.
    if message=='request generation changed before publication':
        return GenerationChanged(message=message)
    return None
