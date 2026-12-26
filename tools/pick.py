import sys; sys.path.insert(0,'tools')
import image as xbe,listing
ow,lo,hi,k=sys.argv[1],int(sys.argv[2]),int(sys.argv[3]),int(sys.argv[4])
R=[v for v in xbe.ORDER if xbe.ROWS[v]['owner']==ow and lo<=xbe.ROWS[v]['n']<=hi and xbe.ROWS[v]['status']!='matched']
for v in R[2::max(1,len(R)//k)][:k]: print(listing.show(v))
